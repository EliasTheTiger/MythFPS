#!/usr/bin/env python3
"""
fetch_cc0.py - download a curated set of CC0 (public domain) textures and models
for MythFPS from Poly Haven and ambientCG.

Only CC0 sources are used, so every asset can be shipped and modified freely.
Credits are still recorded (Art/CC0/manifest.json + Art/CC0/CREDITS.md) as a
courtesy to the authors.

Output layout (relative to the repo root):

    Art/CC0/
        manifest.json               # every asset fetched (tracked in git)
        CREDITS.md                  # generated from the manifest (tracked)
        PolyHaven/<slug>/           # textures: T_<Name>_D/_N/_R/_AO/_H.<ext>
                                    # models:   <slug>_2k.gltf (+ .bin + textures/)
                                    #           or <slug>_2k.fbx (+ textures/)
        AmbientCG/<AssetId>/        # textures: T_<Name>_D/_N/_R/_AO/_H.png

Usage (Windows, from the repo root):

    py Tools\\fetch_cc0.py --dry-run          # list what would be downloaded
    py Tools\\fetch_cc0.py                    # download everything (top 3 per keyword)
    py Tools\\fetch_cc0.py --per-keyword 5    # more matches per keyword
    py Tools\\fetch_cc0.py --limit 10         # stop after 10 assets in total
    py Tools\\fetch_cc0.py --sources polyhaven --kinds models
    py Tools\\fetch_cc0.py --credits-only     # regenerate CREDITS.md from manifest
    py Tools\\fetch_cc0.py --curated          # only the curated set (Tools/cc0_curated.json)

Standard library only (urllib, json, zipfile, argparse). Re-running is safe:
files that already exist with the expected size are skipped, and the manifest
is merged rather than overwritten.
"""

from __future__ import annotations

import argparse
import io
import json
import os
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path

# --------------------------------------------------------------------------- #
# Configuration
# --------------------------------------------------------------------------- #

USER_AGENT = "MythFPS-asset-fetch/1.0"
TIMEOUT_S = 60
MAX_RETRIES = 4
BACKOFF_BASE_S = 2.0

REPO_ROOT = Path(__file__).resolve().parent.parent
OUT_ROOT = REPO_ROOT / "Art" / "CC0"

POLYHAVEN_API = "https://api.polyhaven.com"
POLYHAVEN_SITE = "https://polyhaven.com/a/"
AMBIENTCG_API = "https://ambientcg.com/api/v2/full_json"
AMBIENTCG_SITE = "https://ambientcg.com/view?id="
AMBIENTCG_GET = "https://ambientcg.com/get?file="

RESOLUTION = "2k"           # Poly Haven resolution key
AMBIENTCG_ATTR = "2K-PNG"   # ambientCG download attribute (fallback: 2K-JPG)

# Displacement maps above this size are skipped ("displacement if small").
MAX_DISPLACEMENT_BYTES = 12 * 1024 * 1024

# Texture wishlist: (search keywords, short label used in logs).
# A keyword matches a Poly Haven asset if it appears in its slug, name, tags
# or categories; for ambientCG it is passed as the q= search query.
TEXTURE_WISHLIST = [
    "marble",
    "limestone",
    "sandstone",
    "ancient stone wall",
    "ruined wall",
    "cobblestone",
    "paving",
    "rock",
    "cliff",
    "forest ground",
    "dirt",
    "dry grass",
    "bark",
    "wood planks",
    "rusty metal",
    "bronze",
    "plaster",
]

# Model wishlist (Poly Haven only - ambientCG models are rare and not CC0-gltf).
MODEL_WISHLIST = [
    "rock",
    "boulder",
    "column",
    "ruins",
    "statue",
    "olive",
    "dead tree",
    "tree",
    "shrub",
    "bush",
    "amphora",
    "pottery",
    "vase",
    "crate",
    "barrel",
]

# Canonical map suffixes. Each entry: suffix -> ordered list of candidate keys
# (lower-cased) as they appear in the Poly Haven /files response.
POLYHAVEN_MAPS = {
    "D": ["diffuse", "diff", "albedo", "color", "col"],
    "N": ["nor_dx", "normal_dx", "nor_gl", "normal"],   # DirectX first (UE)
    "R": ["rough", "roughness"],
    "AO": ["ao", "ambientocclusion"],
    "ARM": ["arm"],                                      # packed AO / Rough / Metal (R/G/B)
    "H": ["displacement", "disp", "height"],
}

# Category recorded for keyword-fetched models (SetupArt.py picks collision / foliage
# handling from it; curated models carry their own category in cc0_curated.json).
MODEL_KEYWORD_CATEGORY = {
    "rock": "rock", "boulder": "rock", "column": "arch", "ruins": "arch",
    "statue": "statue", "olive": "tree", "dead tree": "tree", "tree": "tree",
    "shrub": "foliage", "bush": "foliage", "amphora": "prop", "pottery": "prop",
    "vase": "prop", "crate": "prop", "barrel": "prop",
}

# Curated set (committed, read by SetupArt.py too): Poly Haven slugs with the surface
# role of each texture and the category of each model. Fetched by --curated.
CURATED_FILE = REPO_ROOT / "Tools" / "cc0_curated.json"

# ambientCG zip member suffixes (file name ends with _<Suffix>.<ext>).
AMBIENTCG_MAPS = {
    "D": ["Color", "Albedo", "Diffuse"],
    "N": ["NormalDX", "NormalGL", "Normal"],
    "R": ["Roughness"],
    "AO": ["AmbientOcclusion", "AO"],
    "H": ["Displacement", "Height"],
}


# --------------------------------------------------------------------------- #
# HTTP helpers
# --------------------------------------------------------------------------- #

def _request(url: str) -> bytes:
    """GET a URL with retries and exponential backoff. Returns the body."""
    last_err: Exception | None = None
    for attempt in range(MAX_RETRIES):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(req, timeout=TIMEOUT_S) as resp:
                return resp.read()
        except urllib.error.HTTPError as e:
            last_err = e
            # 4xx (other than 429 rate-limit) won't get better by retrying.
            if 400 <= e.code < 500 and e.code != 429:
                break
        except (urllib.error.URLError, TimeoutError, ConnectionError, OSError) as e:
            last_err = e
        wait = BACKOFF_BASE_S * (2 ** attempt)
        print(f"    ! {url} failed ({last_err}); retry in {wait:.0f}s", file=sys.stderr)
        time.sleep(wait)
    raise RuntimeError(f"GET {url} failed: {last_err}")


def get_json(url: str):
    return json.loads(_request(url).decode("utf-8"))


def download(url: str, dest: Path, expected_size: int | None, dry_run: bool) -> bool:
    """Download url -> dest. Skips if dest exists (and size matches when known).

    Writes to a temporary .part file first so an interrupted run never leaves a
    truncated file that would later be mistaken for a complete download.
    Returns True if the file is present (downloaded or already there).
    """
    if dest.exists() and (expected_size is None or dest.stat().st_size == expected_size):
        print(f"    = {dest.relative_to(REPO_ROOT)} (exists)")
        return True
    size_txt = f" ({expected_size / 1048576:.1f} MB)" if expected_size else ""
    if dry_run:
        print(f"    + would fetch {dest.relative_to(REPO_ROOT)}{size_txt}")
        return False
    print(f"    + {dest.relative_to(REPO_ROOT)}{size_txt}")
    dest.parent.mkdir(parents=True, exist_ok=True)
    data = _request(url)
    tmp = dest.with_name(dest.name + ".part")
    tmp.write_bytes(data)
    os.replace(tmp, dest)
    return True


def safe_relpath(rel: str) -> Path:
    """Validate a relative path from an API 'include' map (no '..', no absolute)."""
    p = Path(rel.replace("\\", "/"))
    if p.is_absolute() or any(part in ("..", "") for part in p.parts) or ":" in rel:
        raise ValueError(f"unsafe include path: {rel!r}")
    return p


def pascal(name: str) -> str:
    """'Rock Wall 02' -> 'RockWall02' (used for T_<Name>_X file names)."""
    words = re.split(r"[^A-Za-z0-9]+", name)
    return "".join(w[:1].upper() + w[1:] for w in words if w) or "Asset"


# --------------------------------------------------------------------------- #
# Poly Haven
# --------------------------------------------------------------------------- #

def polyhaven_catalog(kind: str) -> dict:
    """Fetch the full Poly Haven asset list of a kind ('textures' or 'models').

    The /assets endpoint has no free-text search, so we download the whole
    list once (a few hundred KB) and match keywords locally.
    """
    return get_json(f"{POLYHAVEN_API}/assets?t={kind}")


def polyhaven_matches(catalog: dict, keyword: str, top_n: int) -> list[str]:
    """Return the top_n slugs matching every word of keyword, by download_count."""
    words = keyword.lower().split()
    hits = []
    for slug, info in catalog.items():
        hay = " ".join(
            [slug, str(info.get("name", ""))]
            + [str(t) for t in info.get("tags", [])]
            + [str(c) for c in info.get("categories", [])]
        ).lower().replace("_", " ")
        if all(w in hay for w in words):
            hits.append((info.get("download_count", 0), slug))
    hits.sort(reverse=True)
    return [slug for _, slug in hits[:top_n]]


def _ph_pick(files: dict, candidates: list[str]) -> dict | None:
    """Find the first candidate map key (case-insensitive) in a /files response."""
    lower = {k.lower(): k for k in files}
    for c in candidates:
        if c in lower:
            return files[lower[c]]
    return None


def polyhaven_texture(slug: str, info: dict, dry_run: bool) -> dict:
    files = get_json(f"{POLYHAVEN_API}/files/{slug}")
    out_dir = OUT_ROOT / "PolyHaven" / slug
    name = pascal(info.get("name", slug))
    entry_files = []
    for suffix, keys in POLYHAVEN_MAPS.items():
        m = _ph_pick(files, keys)
        if not m or RESOLUTION not in m:
            continue
        res = m[RESOLUTION]
        fmt = "png" if "png" in res else ("jpg" if "jpg" in res else None)
        if not fmt:
            continue
        f = res[fmt]
        size = f.get("size")
        if suffix == "H" and size and size > MAX_DISPLACEMENT_BYTES:
            # Try the JPG variant before giving up on a large PNG height map.
            if fmt == "png" and "jpg" in res and res["jpg"].get("size", 0) <= MAX_DISPLACEMENT_BYTES:
                fmt, f, size = "jpg", res["jpg"], res["jpg"].get("size")
            else:
                print(f"    - skip displacement ({size / 1048576:.1f} MB)")
                continue
        dest = out_dir / f"T_{name}_{suffix}.{fmt}"
        download(f["url"], dest, size, dry_run)
        entry_files.append(dest.relative_to(OUT_ROOT).as_posix())
    return {"files": entry_files}


def _ph_model_container(files: dict, container: str, out_dir: Path, dry_run: bool) -> list[str] | None:
    """Download one container ('gltf' or 'fbx') of a /files entry with its includes.
    Returns the manifest-relative paths, or None when the container is not offered."""
    node = files.get(container, {})
    # Prefer 2k; otherwise fall back to whatever resolution is offered.
    res = (node.get(RESOLUTION) or next(iter(node.values()), None)) if node else None
    if not res or container not in res:
        return None
    main = res[container]
    main_name = Path(urllib.parse.urlparse(main["url"]).path).name
    dest = out_dir / main_name
    download(main["url"], dest, main.get("size"), dry_run)
    out = [dest.relative_to(OUT_ROOT).as_posix()]
    for rel, inc in (main.get("include") or {}).items():
        try:
            rel_path = safe_relpath(rel)
        except ValueError as e:
            print(f"    ! {e}", file=sys.stderr)
            continue
        inc_dest = out_dir / rel_path
        download(inc["url"], inc_dest, inc.get("size"), dry_run)
        out.append(inc_dest.relative_to(OUT_ROOT).as_posix())
    return out


def polyhaven_model(slug: str, info: dict, dry_run: bool, also_fbx: bool = False) -> dict:
    """Download a model as glTF (preferred) or FBX at 2k with its includes.

    The /files entry looks like:
        files["gltf"]["2k"]["gltf"] = {"url", "size", "md5",
                                       "include": {"textures/x_2k.jpg": {...},
                                                   "x.bin": {...}}}
    The include keys are paths relative to the main file; we reproduce them.
    also_fbx (curated "fbx": true - models made of several meshes): the FBX is fetched too, so
    SetupArt.py can re-import it with the legacy importer's combine_meshes when the glTF import
    yields several static meshes. Its textures usually share names with the glTF ones (skipped).
    """
    files = get_json(f"{POLYHAVEN_API}/files/{slug}")
    out_dir = OUT_ROOT / "PolyHaven" / slug
    for container in ("gltf", "fbx"):
        entry_files = _ph_model_container(files, container, out_dir, dry_run)
        if entry_files is None:
            continue
        result = {"files": entry_files, "format": container}
        if also_fbx and container == "gltf":
            fbx = _ph_model_container(files, "fbx", out_dir, dry_run)
            if fbx:
                result["files"] = entry_files + [f for f in fbx if f not in entry_files]
                result["fbx"] = fbx[0]
            else:
                print(f"    ! {slug}: no fbx download offered", file=sys.stderr)
        return result
    print(f"    ! {slug}: no gltf/fbx download found", file=sys.stderr)
    return {"files": []}


def fetch_polyhaven(kinds: list[str], top_n: int, budget: "Budget",
                    dry_run: bool, manifest: dict) -> None:
    plan = []
    if "textures" in kinds:
        plan.append(("textures", TEXTURE_WISHLIST, polyhaven_texture))
    if "models" in kinds:
        plan.append(("models", MODEL_WISHLIST, polyhaven_model))

    for kind, wishlist, handler in plan:
        print(f"\n== Poly Haven {kind} ==")
        try:
            catalog = polyhaven_catalog(kind)
        except RuntimeError as e:
            print(f"  ! cannot list Poly Haven {kind}: {e}", file=sys.stderr)
            continue
        for keyword in wishlist:
            slugs = polyhaven_matches(catalog, keyword, top_n)
            print(f"\n[{keyword}] -> {', '.join(slugs) or '(no match)'}")
            for slug in slugs:
                key = f"PolyHaven/{slug}"
                # Assets from earlier runs are re-checked (cheap: existing files
                # are skipped) so interrupted downloads get completed.
                if not budget.take(key):
                    continue
                info = catalog[slug]
                print(f"  * {slug} ({info.get('name', slug)}, "
                      f"{info.get('download_count', 0)} downloads)")
                try:
                    result = handler(slug, info, dry_run)
                except (RuntimeError, KeyError, ValueError) as e:
                    print(f"  ! {slug}: {e}", file=sys.stderr)
                    continue
                if dry_run:
                    continue
                previous = manifest.get(key, {})
                manifest[key] = {
                    **{k: v for k, v in previous.items() if k in CURATED_KEYS},
                    "source": "PolyHaven",
                    "slug": slug,
                    "name": info.get("name", slug),
                    "type": "model" if kind == "models" else "texture",
                    "license": "CC0",
                    "url": POLYHAVEN_SITE + slug,
                    "authors": sorted((info.get("authors") or {}).keys()),
                    "keywords": sorted(set(manifest.get(key, {}).get("keywords", []) + [keyword])),
                    **result,
                }
                if kind == "models" and "category" not in manifest[key]:
                    manifest[key]["category"] = MODEL_KEYWORD_CATEGORY.get(keyword, "prop")


CURATED_KEYS = ("curated", "role", "surface", "overlay", "category", "size", "usage")


def load_curated() -> dict:
    if not CURATED_FILE.exists():
        print(f"  ! no {CURATED_FILE}", file=sys.stderr)
        return {}
    return json.loads(CURATED_FILE.read_text(encoding="utf-8"))


def fetch_curated(kinds: list[str], budget: "Budget", dry_run: bool, manifest: dict) -> None:
    """Download the hand-picked Poly Haven slugs of Tools/cc0_curated.json.

    Texture entries record "role" (+ "surface": the MI_PBR_<key> instances using the set,
    "overlay": used as the moss/dust slope layer); model entries record "category"
    (+ "size", "usage"). Slugs missing from the catalog are reported and skipped.
    """
    curated = load_curated()
    plan = []
    if "textures" in kinds:
        plan.append(("textures", curated.get("textures", []), polyhaven_texture))
    if "models" in kinds:
        plan.append(("models", curated.get("models", []), polyhaven_model))
    for kind, items, handler in plan:
        print(f"\n== Poly Haven curated {kind} ({len(items)}) ==")
        try:
            catalog = polyhaven_catalog(kind)
        except RuntimeError as e:
            print(f"  ! cannot list Poly Haven {kind}: {e}", file=sys.stderr)
            catalog = {}
        for item in items:
            slug = item.get("slug")
            if not slug:
                continue
            key = f"PolyHaven/{slug}"
            if not budget.take(key):
                continue
            info = catalog.get(slug)
            if info is None:
                try:
                    info = get_json(f"{POLYHAVEN_API}/info/{slug}")
                except RuntimeError as e:
                    print(f"  ! {slug}: not on Poly Haven ({e})", file=sys.stderr)
                    continue
                if not isinstance(info, dict) or not info:
                    print(f"  ! {slug}: not on Poly Haven", file=sys.stderr)
                    continue
            print(f"  * {slug} ({info.get('name', slug)})")
            try:
                if kind == "models":
                    result = handler(slug, info, dry_run, also_fbx=bool(item.get("fbx")))
                else:
                    result = handler(slug, info, dry_run)
            except (RuntimeError, KeyError, ValueError) as e:
                print(f"  ! {slug}: {e}", file=sys.stderr)
                continue
            if dry_run:
                continue
            if not result.get("files"):
                print(f"  ! {slug}: nothing downloaded", file=sys.stderr)
                continue
            meta = {"curated": True}
            if kind == "textures":
                meta["role"] = item.get("role", "")
                meta["surface"] = list(item.get("surface", []))
                if item.get("overlay"):
                    meta["overlay"] = True
            else:
                meta["category"] = item.get("category", "prop")
                for k in ("size", "usage"):
                    if k in item:
                        meta[k] = item[k]
            manifest[key] = {
                "source": "PolyHaven",
                "slug": slug,
                "name": info.get("name", slug),
                "type": "model" if kind == "models" else "texture",
                "license": "CC0",
                "url": POLYHAVEN_SITE + slug,
                "authors": sorted((info.get("authors") or {}).keys()),
                "keywords": manifest.get(key, {}).get("keywords", []),
                **meta,
                **result,
            }


# --------------------------------------------------------------------------- #
# ambientCG
# --------------------------------------------------------------------------- #

def ambientcg_search(keyword: str, top_n: int) -> list[dict]:
    params = urllib.parse.urlencode({
        "type": "Material",
        "q": keyword,
        "sort": "Popular",
        "limit": top_n,
        "include": "downloadData",
    })
    data = get_json(f"{AMBIENTCG_API}?{params}")
    return data.get("foundAssets", [])[:top_n]


def _acg_find_zip(asset: dict) -> tuple[str, int | None]:
    """Locate the 2K-PNG (else 2K-JPG) zip URL in an ambientCG v2 asset record.

    Shape: asset["downloadFolders"][<folder>]["downloadFiletypeCategories"]
                ["zip"]["downloads"] = [{"attribute": "2K-PNG",
                                         "downloadLink"/"fullDownloadPath": ...,
                                         "size": ...}, ...]
    Falls back to the documented /get?file=<id>_2K-PNG.zip link.
    """
    downloads = []
    for folder in (asset.get("downloadFolders") or {}).values():
        cats = folder.get("downloadFiletypeCategories") or {}
        downloads += (cats.get("zip") or {}).get("downloads") or []
    for attr in (AMBIENTCG_ATTR, "2K-JPG"):
        for d in downloads:
            if d.get("attribute") == attr:
                url = d.get("fullDownloadPath") or d.get("downloadLink")
                if url:
                    return url, d.get("size")
    return f"{AMBIENTCG_GET}{asset['assetId']}_{AMBIENTCG_ATTR}.zip", None


def ambientcg_texture(asset: dict, dry_run: bool) -> dict:
    """Download the material zip and extract only the maps we use, renamed."""
    asset_id = asset["assetId"]
    out_dir = OUT_ROOT / "AmbientCG" / asset_id
    name = pascal(asset_id)
    url, size = _acg_find_zip(asset)

    # If every expected core map already exists, skip the (large) zip download.
    existing = sorted(out_dir.glob(f"T_{name}_*.*")) if out_dir.exists() else []
    if any(p.stem.endswith("_D") for p in existing) and any(p.stem.endswith("_N") for p in existing):
        for p in existing:
            print(f"    = {p.relative_to(REPO_ROOT)} (exists)")
        return {"files": [p.relative_to(OUT_ROOT).as_posix() for p in existing]}

    if dry_run:
        size_txt = f" ({size / 1048576:.1f} MB)" if size else ""
        print(f"    + would fetch {url}{size_txt} -> {out_dir.relative_to(REPO_ROOT)}/T_{name}_*.png")
        return {"files": []}

    print(f"    + {url}")
    blob = _request(url)
    out_dir.mkdir(parents=True, exist_ok=True)
    entry_files = []
    with zipfile.ZipFile(io.BytesIO(blob)) as zf:
        members = [m for m in zf.namelist() if not m.endswith("/")]
        for suffix, keys in AMBIENTCG_MAPS.items():
            member = None
            for key in keys:
                member = next((m for m in members
                               if re.search(rf"_{key}\.(png|jpg)$", Path(m).name, re.I)), None)
                if member:
                    break
            if not member:
                continue
            info = zf.getinfo(member)
            if suffix == "H" and info.file_size > MAX_DISPLACEMENT_BYTES:
                print(f"    - skip displacement ({info.file_size / 1048576:.1f} MB)")
                continue
            ext = Path(member).suffix.lower()
            # Write bytes ourselves under a fixed name: never trust zip paths.
            dest = out_dir / f"T_{name}_{suffix}{ext}"
            tmp = dest.with_name(dest.name + ".part")
            tmp.write_bytes(zf.read(member))
            os.replace(tmp, dest)
            print(f"      -> {dest.relative_to(REPO_ROOT)}")
            entry_files.append(dest.relative_to(OUT_ROOT).as_posix())
    return {"files": entry_files}


def fetch_ambientcg(top_n: int, budget: "Budget", dry_run: bool, manifest: dict) -> None:
    print("\n== ambientCG materials ==")
    for keyword in TEXTURE_WISHLIST:
        try:
            assets = ambientcg_search(keyword, top_n)
        except RuntimeError as e:
            print(f"  ! search '{keyword}' failed: {e}", file=sys.stderr)
            continue
        print(f"\n[{keyword}] -> {', '.join(a.get('assetId', '?') for a in assets) or '(no match)'}")
        for asset in assets:
            asset_id = asset.get("assetId")
            if not asset_id:
                continue
            key = f"AmbientCG/{asset_id}"
            if not budget.take(key):
                continue
            print(f"  * {asset_id}")
            try:
                result = ambientcg_texture(asset, dry_run)
            except (RuntimeError, zipfile.BadZipFile, KeyError) as e:
                print(f"  ! {asset_id}: {e}", file=sys.stderr)
                continue
            if dry_run:
                continue
            manifest[key] = {
                "source": "AmbientCG",
                "slug": asset_id,
                "name": asset.get("displayName") or asset_id,
                "type": "texture",
                "license": "CC0",
                "url": AMBIENTCG_SITE + asset_id,
                "authors": ["ambientCG"],
                "keywords": sorted(set(manifest.get(key, {}).get("keywords", []) + [keyword])),
                **result,
            }


# --------------------------------------------------------------------------- #
# Budget (--limit) and manifest / credits
# --------------------------------------------------------------------------- #

class Budget:
    """Counts distinct assets; enforces --limit and de-duplicates across keywords."""

    def __init__(self, limit: int | None):
        self.limit = limit
        self.seen: set[str] = set()

    def take(self, key: str) -> bool:
        if key in self.seen:
            return False
        if self.limit is not None and len(self.seen) >= self.limit:
            return False
        self.seen.add(key)
        return True


def load_manifest() -> dict:
    path = OUT_ROOT / "manifest.json"
    if not path.exists():
        return {}
    data = json.loads(path.read_text(encoding="utf-8"))
    return {f"{a['source']}/{a['slug']}": a for a in data.get("assets", [])}


def save_manifest(manifest: dict) -> None:
    OUT_ROOT.mkdir(parents=True, exist_ok=True)
    assets = [manifest[k] for k in sorted(manifest)]
    doc = {
        "generator": "Tools/fetch_cc0.py",
        "license_note": "All assets are CC0 1.0 Universal (public domain dedication).",
        "assets": assets,
    }
    (OUT_ROOT / "manifest.json").write_text(
        json.dumps(doc, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def write_credits(manifest: dict) -> None:
    lines = [
        "# CC0 asset credits",
        "",
        "Generated by `Tools/fetch_cc0.py` from `manifest.json` - do not edit by hand.",
        "",
        "All assets below are released under **CC0 1.0 Universal** (public domain).",
        "Attribution is not required; it is given here as thanks to the authors.",
        "",
        "- Poly Haven - https://polyhaven.com (CC0)",
        "- ambientCG - https://ambientcg.com (CC0)",
        "",
    ]
    for source in ("PolyHaven", "AmbientCG"):
        items = [a for k, a in sorted(manifest.items()) if a["source"] == source]
        if not items:
            continue
        lines += [f"## {source}", "", "| Asset | Type | Author(s) | Link |", "|---|---|---|---|"]
        for a in items:
            authors = ", ".join(a.get("authors") or []) or "-"
            lines.append(f"| {a['name']} (`{a['slug']}`) | {a['type']} | {authors} | {a['url']} |")
        lines.append("")
    (OUT_ROOT / "CREDITS.md").write_text("\n".join(lines), encoding="utf-8")


# --------------------------------------------------------------------------- #
# Entry point
# --------------------------------------------------------------------------- #

def main() -> int:
    ap = argparse.ArgumentParser(description="Fetch curated CC0 assets for MythFPS.")
    ap.add_argument("--dry-run", action="store_true",
                    help="only list what would be downloaded")
    ap.add_argument("--limit", type=int, default=None,
                    help="maximum number of distinct assets to process in total")
    ap.add_argument("--per-keyword", type=int, default=3,
                    help="top N matches per wishlist keyword (default 3)")
    ap.add_argument("--sources", nargs="+", default=["polyhaven", "ambientcg"],
                    choices=["polyhaven", "ambientcg"])
    ap.add_argument("--kinds", nargs="+", default=["textures", "models"],
                    choices=["textures", "models"])
    ap.add_argument("--credits-only", action="store_true",
                    help="regenerate CREDITS.md from manifest.json and exit")
    ap.add_argument("--curated", action="store_true",
                    help="fetch only the curated Poly Haven set of Tools/cc0_curated.json "
                         "(records surface roles / model categories in the manifest)")
    args = ap.parse_args()

    manifest = load_manifest()
    if args.credits_only:
        write_credits(manifest)
        print(f"Wrote {OUT_ROOT / 'CREDITS.md'}")
        return 0

    budget = Budget(args.limit)
    try:
        if args.curated:
            fetch_curated(args.kinds, budget, args.dry_run, manifest)
        elif "polyhaven" in args.sources:
            fetch_polyhaven(args.kinds, args.per_keyword, budget, args.dry_run, manifest)
        if not args.curated and "ambientcg" in args.sources and "textures" in args.kinds:
            fetch_ambientcg(args.per_keyword, budget, args.dry_run, manifest)
    except KeyboardInterrupt:
        print("\nInterrupted - saving manifest for what finished so far.")
    finally:
        if not args.dry_run:
            save_manifest(manifest)
            write_credits(manifest)

    print(f"\nDone: {len(budget.seen)} asset(s) {'planned' if args.dry_run else 'processed'}; "
          f"manifest has {len(manifest)} entr{'y' if len(manifest) == 1 else 'ies'}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
