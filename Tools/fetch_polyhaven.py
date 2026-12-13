"""
Пепел Олимпа / MythFPS: downloads the photoscanned CC0 materials and props listed in
Art/External/polyhaven.json from Poly Haven (https://polyhaven.com, CC0 1.0) into
Art/External/PolyHaven/ (git-ignored). Twin of Tools/FetchPolyHaven.ps1, stdlib only.

  python Tools/fetch_polyhaven.py [--res 2k] [--textures-only] [--models-only] [--only id1,id2]

Files already present with the expected size are skipped, so re-running is cheap.
Tools/SetupArt.py imports whatever is there; anything missing falls back to the
generated textures in Art/Textures, so the game works without this step.
"""
import argparse
import json
import os
import sys
import time
import urllib.error
import urllib.request

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
MANIFEST = os.path.join(ROOT, "Art", "External", "polyhaven.json")
OUT = os.path.join(ROOT, "Art", "External", "PolyHaven")
API = "https://api.polyhaven.com"
UA = "MythFPS-AssetFetcher/1.0"
TEX_MAPS = ("Diffuse", "nor_dx", "arm")
SKIP_KEYS = ("fbx", "gltf", "blend", "usd", "mtlx")

stats = {"downloaded": 0, "skipped": 0, "failed": 0, "bytes": 0}
failures = []


def get(url, retries=3):
    last = None
    for attempt in range(retries):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": UA})
            with urllib.request.urlopen(req, timeout=120) as resp:
                return resp.read()
        except urllib.error.HTTPError as exc:
            if exc.code == 404:
                raise
            last = exc
        except Exception as exc:  # network hiccup: back off and retry
            last = exc
        time.sleep(1.5 * (attempt + 1))
    raise last


def get_json(url, retries=3):
    return json.loads(get(url, retries).decode("utf-8"))


def download(url, dest, size=None):
    if os.path.isfile(dest) and (size is None or os.path.getsize(dest) == size):
        stats["skipped"] += 1
        return True
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    try:
        data = get(url)
    except Exception as exc:
        stats["failed"] += 1
        failures.append("%s (%s)" % (url, exc))
        print("  ! %s: %s" % (os.path.basename(dest), exc))
        return False
    if size is not None and len(data) != size:
        print("  ! size mismatch for %s (%d != %d), keeping it" % (os.path.basename(dest), len(data), size))
    tmp = dest + ".part"
    with open(tmp, "wb") as fh:
        fh.write(data)
    os.replace(tmp, dest)
    stats["downloaded"] += 1
    stats["bytes"] += len(data)
    print("  + %s (%.1f MB)" % (os.path.basename(dest), len(data) / 1048576.0))
    return True


def pick(entry, res, formats=("jpg", "png")):
    """entry = {"2k": {"jpg": {url,size,md5}}} -> (url, size) or None."""
    if not isinstance(entry, dict):
        return None
    by_fmt = entry.get(res) or entry.get("2k") or entry.get("1k")
    if not isinstance(by_fmt, dict):
        return None
    for fmt in formats:
        f = by_fmt.get(fmt)
        if isinstance(f, dict) and "url" in f:
            return f["url"], f.get("size")
    return None


def fetch_texture(asset, res):
    tid = asset["id"]
    print("texture " + tid)
    try:
        files = get_json("%s/files/%s" % (API, tid))
    except Exception as exc:
        stats["failed"] += 1
        failures.append("%s: api (%s)" % (tid, exc))
        print("  ! api: %s" % exc)
        return
    keys = list(TEX_MAPS) + (["Displacement"] if asset.get("disp") else [])
    for key in keys:
        found = pick(files.get(key), res, ("png", "jpg") if key == "Displacement" else ("jpg", "png"))
        if not found:
            print("  ? no %s %s map" % (res, key))
            continue
        url, size = found
        download(url, os.path.join(OUT, "Textures", tid, url.rsplit("/", 1)[-1]), size)


def fetch_model(asset, res):
    mid = asset["id"]
    print("model " + mid)
    try:
        files = get_json("%s/files/%s" % (API, mid))
    except Exception as exc:
        stats["failed"] += 1
        failures.append("%s: api (%s)" % (mid, exc))
        print("  ! api: %s" % exc)
        return
    folder = os.path.join(OUT, "Models", mid)
    fbx = ((files.get("fbx") or {}).get(res) or (files.get("fbx") or {}).get("2k") or {}).get("fbx")
    if not fbx:
        print("  ! no fbx")
        stats["failed"] += 1
        failures.append("%s: no fbx" % mid)
        return
    download(fbx["url"], os.path.join(folder, fbx["url"].rsplit("/", 1)[-1]), fbx.get("size"))
    have = set()
    for rel, info in sorted((fbx.get("include") or {}).items()):
        name = rel.rsplit("/", 1)[-1]
        if rel.lower().endswith(".exr"):
            # EXR normals/roughness are large and need no float precision here:
            # take the jpg twin (DirectX normal) from the jpg folder instead.
            if "_nor_gl_" in name:
                jpg = info["url"].replace("/exr/", "/jpg/").replace("_nor_gl_", "_nor_dx_").rsplit(".", 1)[0] + ".jpg"
                target = os.path.join(folder, "textures", jpg.rsplit("/", 1)[-1])
                if download(jpg, target):
                    have.add(os.path.basename(target))
            continue
        if download(info["url"], os.path.join(folder, *rel.split("/")), info.get("size")):
            have.add(name)
    # Top-level maps (jpg, DirectX normal, packed AO/rough/metal) of the main material.
    for key, entry in files.items():
        if key in SKIP_KEYS:
            continue
        low = key.lower()
        if key not in TEX_MAPS and "alpha" not in low and "opacity" not in low:
            continue
        found = pick(entry, res)
        if not found:
            continue
        url, size = found
        name = url.rsplit("/", 1)[-1]
        if name in have:
            continue
        download(url, os.path.join(folder, "textures", name), size)


def write_credits(manifest):
    lines = ["# Poly Haven assets", "",
             "Photoscanned materials and models by [Poly Haven](https://polyhaven.com), released under",
             "[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) (public domain). Thank you to the",
             "Poly Haven team and their artists; consider supporting them at https://www.patreon.com/polyhaven.",
             "", "Downloaded by Tools/FetchPolyHaven.ps1 / Tools/fetch_polyhaven.py from Art/External/polyhaven.json.", ""]
    offline = [0]
    for title, items in (("Textures", manifest.get("textures", [])), ("Models", manifest.get("models", []))):
        lines += ["## " + title, ""]
        for item in items:
            authors = ""
            display = item["id"]
            if offline[0] < 3:  # stop asking after a few failures (no network)
                try:
                    info = get_json("%s/info/%s" % (API, item["id"]), retries=1)
                    names = sorted((info.get("authors") or {}).keys())
                    if names:
                        authors = " by " + ", ".join(names)
                    display = info.get("name") or item["id"]
                    offline[0] = 0
                except Exception:
                    offline[0] += 1
            lines.append("- [%s](https://polyhaven.com/a/%s)%s (CC0): %s" % (
                display, item["id"], authors, item.get("role") or item.get("usage") or ""))
        lines.append("")
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, "CREDITS.md"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--res", default=None)
    ap.add_argument("--textures-only", action="store_true")
    ap.add_argument("--models-only", action="store_true")
    ap.add_argument("--only", default="")
    args = ap.parse_args()
    with open(MANIFEST, encoding="utf-8") as fh:
        manifest = json.load(fh)
    res = args.res or manifest.get("resolution", "2k")
    only = set(filter(None, args.only.split(",")))
    if not args.models_only:
        for t in manifest.get("textures", []):
            if not only or t["id"] in only:
                fetch_texture(t, res)
    if not args.textures_only:
        for m in manifest.get("models", []):
            if not only or m["id"] in only:
                fetch_model(m, res)
    try:
        write_credits(manifest)
    except Exception as exc:
        print("credits: %s" % exc)
    print("Poly Haven: %d downloaded (%.0f MB), %d up to date, %d failed" % (
        stats["downloaded"], stats["bytes"] / 1048576.0, stats["skipped"], stats["failed"]))
    for f in failures[:30]:
        print("  failed: " + f)
    return 0 if stats["failed"] == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
