"""Procedural decal textures and material helper maps for MythFPS (original, generated from math).

Outputs
  Art/Textures/Decals/T_Decal_<Name>_D.png   RGBA (sRGB colour, alpha = coverage)
  Art/Textures/Decals/T_Decal_<Name>_N.png   tangent normal (UE/DirectX convention)
  Art/Textures/T_MacroNoise.png              tileable low-frequency noise, 3 independent channels
                                             (anti-tiling blend, macro brightness, hue/moss/puddle breakup)
  Art/Textures/T_DetailNormal_N.png          tileable fine-grain detail normal for M_MythPBR
  Art/Textures/T_White_E.png                 white mask (default opacity of M_MythFoliagePBR)

  python Tools/gen/decals.py [Cracks Moss Dirt Scorch IchorStain Blood Macro Detail White]
Same toolset as Tools/gen/textures.py: numpy + Pillow.
"""
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
TEX = os.path.normpath(os.path.join(HERE, "..", "..", "Art", "Textures"))
DECALS = os.path.join(TEX, "Decals")
D = int(os.environ.get("DECAL_SIZE", 512))


def grid(n):
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)
    return xx, yy


def norm01(a):
    a = a - a.min()
    m = a.max()
    return a / m if m > 0 else a


def fbm(n, seed, beta=2.0, lo=2.0, hi=None):
    """Tileable fractal noise by spectral synthesis (1/f^beta), same as textures.py."""
    r = np.random.default_rng(seed)
    F = np.fft.fft2(r.standard_normal((n, n)))
    fx = np.fft.fftfreq(n) * n
    f = np.sqrt(fx[None, :] ** 2 + fx[:, None] ** 2)
    f[0, 0] = 1
    amp = 1.0 / f ** beta
    amp[f < lo] *= (f[f < lo] / lo) ** 4
    if hi:
        amp[f > hi] = 0
    amp[0, 0] = 0
    return norm01(np.real(np.fft.ifft2(F * amp))).astype(np.float32)


def blur(a, sigma):
    n = a.shape[0]
    fx = np.fft.fftfreq(n)
    g = np.exp(-2 * (np.pi * sigma) ** 2 * (fx[None, :] ** 2 + fx[:, None] ** 2))
    return np.real(np.fft.ifft2(np.fft.fft2(a) * g)).astype(np.float32)


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def lerp(a, b, t):
    return a + (b - a) * t


def col(rgb):
    return np.array(rgb, np.float32)[None, None, :]


def normal_from_height(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * strength
    nrm = np.stack([-dx, dy, np.ones_like(h)], -1)  # +dy: DirectX (UE) green
    nrm /= np.linalg.norm(nrm, axis=-1, keepdims=True)
    return nrm


def voronoi(n, seed, cells, jitter=0.9):
    xx, yy = grid(n)
    r = np.random.default_rng(seed)
    pts = (r.random((cells, cells, 2)) - 0.5) * jitter + 0.5
    size = n / cells
    cx = (xx // size).astype(int)
    cy = (yy // size).astype(int)
    f1 = np.full((n, n), 1e9, np.float32)
    f2 = f1.copy()
    for oy in (-1, 0, 1):
        for ox in (-1, 0, 1):
            nx = cx + ox
            ny = cy + oy
            p = pts[ny % cells, nx % cells]
            px = (nx + p[..., 0]) * size
            py = (ny + p[..., 1]) * size
            d = np.sqrt((xx - px) ** 2 + (yy - py) ** 2)
            closer = d < f1
            f2 = np.where(closer, f1, np.minimum(f2, d))
            f1 = np.where(closer, d, f1)
    return f1, f2


def radial(n, seed, wobble=0.25, inner=0.55, outer=0.95):
    """Soft round coverage with a noisy edge so decals never show their square."""
    xx, yy = grid(n)
    r = np.sqrt((xx / n - 0.5) ** 2 + (yy / n - 0.5) ** 2) * 2.0
    r = r + (fbm(n, seed, 1.8, lo=2) - 0.5) * wobble * 2
    return 1.0 - smooth(inner, outer, r), r


def save_decal(name, albedo, alpha, height, strength=4.0):
    os.makedirs(DECALS, exist_ok=True)
    # Fade the last pixels to zero whatever the pattern did.
    n = alpha.shape[0]
    xx, yy = grid(n)
    border = np.minimum(np.minimum(xx, n - 1 - xx), np.minimum(yy, n - 1 - yy)) / (n * 0.04)
    alpha = np.clip(alpha, 0, 1) * np.clip(border, 0, 1)
    srgb = np.clip(albedo, 0, 1) ** (1 / 2.2)
    rgba = np.concatenate([srgb, alpha[..., None]], -1)
    Image.fromarray((rgba * 255 + 0.5).astype(np.uint8), "RGBA").save(
        os.path.join(DECALS, "T_Decal_%s_D.png" % name), optimize=True)
    nrm = normal_from_height(height * np.clip(alpha * 1.5, 0, 1), strength * n / 512)
    Image.fromarray(((nrm * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8), "RGB").save(
        os.path.join(DECALS, "T_Decal_%s_N.png" % name), optimize=True)
    print("saved decal", name)


def splatter(n, seed, blobs=1, drops=40, streaks=10, spread=0.42):
    """Central blob + flung droplets + streaks pointing away from the centre."""
    xx, yy = grid(n)
    u = xx / n - 0.5
    v = yy / n - 0.5
    r = np.random.default_rng(seed)
    warp = (fbm(n, seed + 1, 1.6) - 0.5) * 0.18
    cover = np.zeros((n, n), np.float32)
    for _ in range(blobs):
        cx, cy = r.normal(0, 0.04, 2)
        rad = r.uniform(0.14, 0.2)
        d = np.sqrt((u - cx) ** 2 + (v - cy) ** 2) + warp
        cover = np.maximum(cover, 1 - smooth(rad * 0.85, rad, d))
    for _ in range(drops):
        ang = r.uniform(0, 2 * np.pi)
        dist = r.uniform(0.12, spread)
        size = r.uniform(0.004, 0.022) * (1.2 - dist)
        cx, cy = np.cos(ang) * dist, np.sin(ang) * dist
        d = np.sqrt((u - cx) ** 2 + (v - cy) ** 2)
        cover = np.maximum(cover, 1 - smooth(size * 0.7, size, d))
    for _ in range(streaks):
        ang = r.uniform(0, 2 * np.pi)
        ca, sa = np.cos(ang), np.sin(ang)
        along = u * ca + v * sa
        across = -u * sa + v * ca
        length = r.uniform(0.2, spread)
        width = r.uniform(0.004, 0.011)
        taper = width * (1 - smooth(0.1, length, along))
        m = (along > 0.08) & (along < length)
        s = np.where(m, 1 - smooth(taper * 0.6, taper + 1e-4, np.abs(across)), 0)
        cover = np.maximum(cover, s.astype(np.float32))
    return np.clip(cover, 0, 1)


# ------------------------------------------------------------------ decals
def cracks():
    n = D
    f1, f2 = voronoi(n, 101, 7, 1.0)
    edge = f2 - f1
    fine_f1, fine_f2 = voronoi(n, 102, 16, 1.0)
    w = fbm(n, 103, 1.5)
    main = 1 - smooth(0.8, 2.6 + w * 2.0, edge)
    fine = (1 - smooth(0.4, 1.4, fine_f2 - fine_f1)) * (fbm(n, 104, 1.8) > 0.55)
    keep, _ = radial(n, 105, 0.3, 0.35, 0.9)
    crack = np.clip(main + fine * 0.35, 0, 1) * (fbm(n, 106, 1.7) > 0.35) * keep
    halo = blur(crack, 3.0)
    alpha = np.clip(crack + halo * 0.6, 0, 1)
    albedo = lerp(col((0.16, 0.15, 0.13)), col((0.025, 0.022, 0.02)), crack[..., None])
    save_decal("Cracks", albedo, alpha, -crack * 0.6 - halo * 0.2, strength=10)


def moss():
    n = D
    keep, _ = radial(n, 201, 0.35, 0.3, 0.95)
    patches = fbm(n, 202, 2.0)
    clumps = smooth(0.34, 0.52, patches * 0.7 + fbm(n, 203, 1.2, lo=8) * 0.3) * keep
    tone = fbm(n, 204, 1.4, lo=6)
    albedo = lerp(col((0.06, 0.09, 0.025)), col((0.2, 0.26, 0.07)), tone[..., None])
    albedo = lerp(albedo, col((0.28, 0.27, 0.12)), (fbm(n, 205, 1.8) > 0.7)[..., None] * 0.6)
    height = clumps * 0.5 + fbm(n, 206, 1.0, lo=20) * 0.4 * clumps
    save_decal("Moss", albedo, clumps, height, strength=8)


def dirt():
    n = D
    keep, _ = radial(n, 301, 0.45, 0.2, 1.0)
    cover = smooth(0.3, 0.75, fbm(n, 302, 1.9) * 0.6 + fbm(n, 303, 1.3, lo=6) * 0.4) * keep
    albedo = lerp(col((0.09, 0.07, 0.045)), col((0.22, 0.17, 0.11)), fbm(n, 304, 1.6)[..., None])
    save_decal("Dirt", albedo, cover * 0.85, cover * 0.2 + fbm(n, 305, 1.0, lo=30) * 0.1 * cover, strength=4)


def scorch():
    n = D
    keep, r = radial(n, 401, 0.3, 0.25, 0.98)
    soot = np.clip(keep * (0.75 + fbm(n, 402, 1.5) * 0.5), 0, 1)
    ring = smooth(0.25, 0.6, r) * (1 - smooth(0.6, 0.95, r))
    albedo = lerp(col((0.012, 0.011, 0.01)), col((0.16, 0.09, 0.045)), (ring * fbm(n, 403, 1.7))[..., None])
    rays = splatter(n, 404, blobs=0, drops=10, streaks=26, spread=0.48) * 0.8
    alpha = np.clip(np.maximum(soot, rays * (1 - smooth(0.3, 0.95, r))), 0, 1)
    save_decal("Scorch", albedo, alpha, -soot * 0.15 + fbm(n, 405, 0.8, lo=40) * 0.15, strength=5)


def ichor():
    n = D
    cover = splatter(n, 501, blobs=2, drops=55, streaks=14)
    depth = blur(cover, 2.0)
    albedo = lerp(col((0.02, 0.35, 0.3)), col((0.25, 1.0, 0.85)), (depth * fbm(n, 502, 1.5))[..., None])
    save_decal("IchorStain", albedo, cover * 0.95, depth * 0.6, strength=6)


def blood():
    n = D
    cover = splatter(n, 601, blobs=1, drops=70, streaks=18)
    depth = blur(cover, 2.0)
    albedo = lerp(col((0.06, 0.004, 0.004)), col((0.28, 0.015, 0.012)), (1 - depth * 0.7)[..., None] * fbm(n, 602, 1.4)[..., None])
    save_decal("Blood", albedo, cover, depth * 0.5, strength=6)


# ------------------------------------------------------------------ material helpers
def macro_noise():
    """Three independent low-frequency tileable noises (linear, non-sRGB)."""
    n = 512
    r = fbm(n, 701, 2.2, lo=2)
    g = fbm(n, 702, 2.0, lo=2)
    b = fbm(n, 703, 1.6, lo=3)
    rgb = np.stack([r, g, b], -1)
    Image.fromarray((rgb * 255 + 0.5).astype(np.uint8), "RGB").save(os.path.join(TEX, "T_MacroNoise.png"), optimize=True)
    print("saved T_MacroNoise")


def detail_normal():
    """Fine stone grain + micro pits: breaks up texture magnification up close."""
    n = 512
    h = fbm(n, 801, 1.1, lo=24) * 0.6 + fbm(n, 802, 0.7, lo=60) * 0.4
    f1, f2 = voronoi(n, 803, 32, 1.0)
    h = h - (1 - smooth(0.0, 3.0, f1)) * 0.25 * (fbm(n, 804, 1.5) > 0.6)
    nrm = normal_from_height(h, 6.0)
    Image.fromarray(((nrm * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8), "RGB").save(os.path.join(TEX, "T_DetailNormal_N.png"), optimize=True)
    print("saved T_DetailNormal_N")


def white():
    """8x8 white grayscale mask (default opacity texture of M_MythFoliagePBR)."""
    Image.fromarray(np.full((8, 8), 255, np.uint8)).save(os.path.join(TEX, "T_White_E.png"))
    print("saved T_White_E")


JOBS = dict(Cracks=cracks, Moss=moss, Dirt=dirt, Scorch=scorch, IchorStain=ichor, Blood=blood,
            Macro=macro_noise, Detail=detail_normal, White=white)

if __name__ == "__main__":
    for job in (sys.argv[1:] or JOBS):
        JOBS[job]()
