"""Procedural, tileable PBR texture sets for MythFPS (original, generated from math).
Outputs Art/Textures/T_<Name>_{D,N,ORM[,E]}.png  (N in UE/DirectX convention)."""
import numpy as np, os, sys
from PIL import Image

N = int(os.environ.get("TEX_SIZE", 1024))
OUT = os.path.join(os.path.dirname(__file__), "..", "..", "Art", "Textures")
os.makedirs(OUT, exist_ok=True)
yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
U, V = xx / N, yy / N

def rng(seed): return np.random.default_rng(seed)

def norm01(a):
    a = a - a.min(); m = a.max()
    return a / m if m > 0 else a

def fbm(seed, beta=2.0, lo=2, hi=None):
    """Tileable fractal noise by spectral synthesis (1/f^beta)."""
    r = rng(seed)
    w = r.standard_normal((N, N))
    F = np.fft.fft2(w)
    fx = np.fft.fftfreq(N) * N
    f = np.sqrt(fx[None, :] ** 2 + fx[:, None] ** 2)
    f[0, 0] = 1
    amp = 1.0 / f ** beta
    amp[f < lo] *= (f[f < lo] / lo) ** 4
    if hi: amp[f > hi] = 0
    amp[0, 0] = 0
    return norm01(np.real(np.fft.ifft2(F * amp))).astype(np.float32)

def blur(a, sigma):
    fx = np.fft.fftfreq(N)
    g = np.exp(-2 * (np.pi * sigma) ** 2 * (fx[None, :] ** 2 + fx[:, None] ** 2))
    return np.real(np.fft.ifft2(np.fft.fft2(a) * g)).astype(np.float32)

def sample(a, x, y):
    """Periodic bilinear sample of a at float pixel coords."""
    x = np.mod(x, N); y = np.mod(y, N)
    x0 = np.floor(x).astype(int); y0 = np.floor(y).astype(int)
    fx = x - x0; fy = y - y0
    x1 = (x0 + 1) % N; y1 = (y0 + 1) % N
    return (a[y0, x0] * (1 - fx) * (1 - fy) + a[y0, x1] * fx * (1 - fy) +
            a[y1, x0] * (1 - fx) * fy + a[y1, x1] * fx * fy).astype(np.float32)

def warp(a, seed, amount):
    dx = fbm(seed, 2.4) - 0.5; dy = fbm(seed + 1, 2.4) - 0.5
    return sample(a, xx + dx * amount, yy + dy * amount)

def voronoi(seed, cells, jitter=0.9):
    """Tileable Voronoi: returns F1, F2 (pixels) and cell id."""
    r = rng(seed)
    pts = (r.random((cells, cells, 2)) - 0.5) * jitter + 0.5
    size = N / cells
    cx = (xx // size).astype(int); cy = (yy // size).astype(int)
    f1 = np.full((N, N), 1e9, np.float32); f2 = f1.copy(); cid = np.zeros((N, N), np.int32)
    for oy in (-1, 0, 1):
        for ox in (-1, 0, 1):
            nx = cx + ox; ny = cy + oy
            p = pts[ny % cells, nx % cells]
            px = (nx + p[..., 0]) * size; py = (ny + p[..., 1]) * size
            d = np.sqrt((xx - px) ** 2 + (yy - py) ** 2)
            ids = (ny % cells) * cells + (nx % cells)
            closer = d < f1
            f2 = np.where(closer, f1, np.minimum(f2, d))
            cid = np.where(closer, ids, cid)
            f1 = np.where(closer, d, f1)
    return f1, f2, cid

def normal_from_height(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * strength
    n = np.stack([-dx, dy, np.ones_like(h)], -1)  # +dy: DirectX (UE) green
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n

def ao_from_height(h, radius=6, power=1.5):
    occ = np.clip((blur(h, radius) - h) * 6 + 1, 0, 1)
    return np.clip(1 - (1 - occ) * power, 0, 1)

def lerp(a, b, t): return a + (b - a) * t
def col(rgb): return np.array(rgb, np.float32)[None, None, :]

def save(name, albedo, height, rough, metal, strength=8.0, emissive=None, ao_power=1.5):
    n = normal_from_height(height, strength * N / 1024)
    ao = ao_from_height(height, power=ao_power)
    albedo = albedo * (0.92 + 0.16 * fbm(999, 0.9, lo=30))[..., None]
    albedo = np.clip(albedo * (0.55 + 0.45 * ao[..., None]), 0, 1)
    srgb = np.clip(albedo, 0, 1) ** (1 / 2.2)
    Image.fromarray((srgb * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, f"T_{name}_D.png"), optimize=True)
    Image.fromarray(((n * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, f"T_{name}_N.png"), optimize=True)
    orm = np.stack([ao, np.clip(rough, 0, 1), np.clip(metal, 0, 1)], -1)
    Image.fromarray((orm * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, f"T_{name}_ORM.png"), optimize=True)
    if emissive is not None:
        Image.fromarray((np.clip(emissive, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, f"T_{name}_E.png"), optimize=True)
    print("saved", name)

def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t)

# ---------------------------------------------------------------- marble
def marble():
    t = (U * 2 + V * 3) * 2 * np.pi
    turb = fbm(11, 2.2) * 9 + fbm(12, 1.6) * 3
    vein = 1 - np.abs(np.sin(t + turb))
    main = vein ** 4
    fine_src = fbm(13, 1.8)
    fine = (1 - np.abs(fine_src * 2 - 1)) ** 40
    gold = (1 - np.abs(np.sin(t * 0.5 + turb * 1.3 + 1.7))) ** 60
    cloud = fbm(14, 2.6)
    base = lerp(col((0.86, 0.84, 0.80)), col((0.74, 0.72, 0.69)), cloud[..., None])
    a = lerp(base, col((0.07, 0.08, 0.08)), np.clip(main * 0.85 + fine * 0.6, 0, 1)[..., None])
    a = lerp(a, col((0.75, 0.55, 0.25)), (gold * 0.6)[..., None])
    chips_f1, chips_f2, _ = voronoi(15, 24)
    chips = smooth(0.0, 4.0, chips_f2 - chips_f1) * (fbm(16, 2.0) > 0.78)
    pits = (fbm(17, 0.8, lo=60) > 0.82).astype(np.float32)
    h = 0.5 - main * 0.08 - fine * 0.03 - (1 - chips) * 0.0 - pits * 0.05 - (fbm(16, 2.0) > 0.8) * 0.25 * (1 - smooth(0, 6, chips_f2 - chips_f1))
    h = blur(h, 0.7)
    rough = 0.22 + cloud * 0.1 + main * 0.25 + pits * 0.4 + (fbm(18, 2.0) > 0.7) * 0.15
    save("Marble", a, h, rough, np.zeros_like(h), strength=6)

# ---------------------------------------------------------------- ashlar sandstone blocks
def ashlar():
    rows = 4; rh = N // rows
    r = rng(21)
    block_id = np.zeros((N, N), np.int32); edge = np.full((N, N), 1e9, np.float32)
    bid = 0
    for row in range(rows):
        widths = []
        rem = N
        while rem > 0:
            w = int(r.integers(int(rh * 1.2), int(rh * 2.4)))
            if rem - w < rh * 1.1: w = rem
            widths.append(w); rem -= w
        offset = int(r.integers(0, N))
        x = offset
        y0, y1 = row * rh, (row + 1) * rh
        for w in widths:
            xs = (np.arange(x, x + w) % N)
            block_id[y0:y1, xs] = bid
            # distance to block edges
            lx = np.arange(w, dtype=np.float32)
            dxe = np.minimum(lx, w - 1 - lx)[None, :]
            ly = np.arange(rh, dtype=np.float32)
            dye = np.minimum(ly, rh - 1 - ly)[:, None]
            edge[y0:y1, xs] = np.minimum(dxe, dye)
            bid += 1; x += w
    rid = rng(22).random(bid + 1).astype(np.float32)
    per = rid[block_id]
    erosion = fbm(23, 1.1) * 12 + fbm(24, 0.9) * 5
    e = edge - erosion * 0.6
    face = smooth(1.0, 14.0, e)
    strata = np.sin(V * 2 * np.pi * 28 + fbm(25, 2.2) * 6) * 0.5 + 0.5
    grain = fbm(26, 1.2, lo=40)
    pits = (fbm(27, 0.9, lo=80) > 0.8).astype(np.float32)
    h = face * (0.6 + per[...] * 0.08 + strata * 0.04 + grain * 0.05) - pits * 0.06 + fbm(28, 2.2) * 0.08
    base = lerp(col((0.66, 0.55, 0.40)), col((0.52, 0.42, 0.30)), per[..., None])
    a = base * (0.85 + strata[..., None] * 0.12 + grain[..., None] * 0.1)
    soot = fbm(29, 2.6) ** 2 * (1 - V) ** 0.3
    a = lerp(a, col((0.12, 0.10, 0.09)), (soot * 0.45)[..., None])
    a = lerp(col((0.22, 0.19, 0.16)), a, face[..., None])
    rough = 0.82 + grain * 0.12 + (1 - face) * 0.06
    save("Ashlar", a, h, rough, np.zeros_like(h), strength=14)

# ---------------------------------------------------------------- rough natural stone (cliffs, rubble)
def rock():
    f1, f2, cid = voronoi(31, 5, 1.0)
    cracks = 1 - smooth(0, 5, f2 - f1)
    h = fbm(32, 2.0) * 0.5 + fbm(33, 1.2) * 0.3 + fbm(39, 0.9, lo=20) * 0.08 - cracks * 0.15 + (1 - f1 / (N / 5)) * 0.12
    h = warp(h, 34, 80)
    strata = np.sin(V * 2 * np.pi * 12 + fbm(35, 2.0) * 8) * 0.5 + 0.5
    a = lerp(col((0.36, 0.33, 0.30)), col((0.50, 0.45, 0.38)), (fbm(36, 2.2) * 0.7 + strata * 0.3)[..., None])
    lichen = smooth(0.62, 0.8, fbm(37, 1.8)) * smooth(0.4, 0.7, h)
    a = lerp(a, col((0.30, 0.33, 0.22)), (lichen * 0.5)[..., None])
    rough = 0.88 + fbm(38, 1.0, lo=50) * 0.1
    save("Rock", a, h, rough, np.zeros_like(h), strength=18)

# ---------------------------------------------------------------- paving (worn flagstones)
def paving():
    f1, f2, cid = voronoi(41, 6, 0.75)
    gap = smooth(2, 12, (f2 - f1) - fbm(42, 2.0) * 6)
    rid = rng(43).random(36).astype(np.float32)[cid]
    wear = fbm(44, 2.2)
    h = gap * (0.55 + rid * 0.05 + wear * 0.08 + fbm(45, 1.3, lo=40) * 0.04)
    base = lerp(col((0.40, 0.37, 0.33)), col((0.26, 0.24, 0.21)), rid[..., None]) * (0.8 + 0.4 * fbm(47, 1.4, lo=20))[..., None]
    a = base * (0.92 + wear[..., None] * 0.1)
    dirt = col((0.18, 0.15, 0.12))
    a = lerp(dirt, a, gap[..., None])
    moss = (1 - gap) * smooth(0.5, 0.7, fbm(46, 2.0))
    a = lerp(a, col((0.20, 0.24, 0.12)), (moss * 0.6)[..., None])
    rough = 0.7 - wear * 0.15 + (1 - gap) * 0.25
    save("Paving", a, h, rough, np.zeros_like(h), strength=16)

# ---------------------------------------------------------------- ground (ash-dusted dry earth with pebbles)
def ground():
    f1, f2, cid = voronoi(51, 10, 1.0)
    cracks = warp(1 - smooth(0, 1.5 + fbm(52, 1.5) * 3, f2 - f1), 501, 40)
    p1, p2, pid = voronoi(53, 48, 1.0)
    pebble_on = rng(54).random(48 * 48).astype(np.float32)[pid] > 0.72
    pebble = np.clip(1 - p1 / (N / 48 * 0.42), 0, 1) ** 0.6 * pebble_on
    h = fbm(55, 2.2) * 0.4 - cracks * 0.25 + pebble * 0.35 + fbm(56, 1.0, lo=60) * 0.05
    soil = lerp(col((0.30, 0.24, 0.18)), col((0.42, 0.36, 0.28)), fbm(57, 2.4)[..., None])
    ash = smooth(0.45, 0.75, fbm(58, 2.0))
    a = lerp(soil, col((0.45, 0.44, 0.42)), (ash * 0.6)[..., None])
    a = lerp(a, col((0.12, 0.10, 0.08)), (cracks * 0.45)[..., None])
    pcol = lerp(col((0.18, 0.16, 0.14)), col((0.50, 0.47, 0.42)), rng(59).random(48 * 48).astype(np.float32)[pid][..., None])
    a = lerp(a, pcol, (pebble > 0.05)[..., None] * 1.0)
    rough = 0.92 - pebble * 0.25
    save("Ground", a, h, rough, np.zeros_like(h), strength=20)

# ---------------------------------------------------------------- bronze with patina
def bronze():
    f1, f2, cid = voronoi(61, 30, 1.0)
    dimple = (f1 / (N / 30)) ** 2
    scratches = np.zeros((N, N), np.float32)
    r = rng(62)
    for _ in range(70):
        ang = r.uniform(-0.4, 0.4) + (np.pi / 2 if r.random() < 0.3 else 0)
        cx, cy, L = r.uniform(0, N), r.uniform(0, N), r.uniform(30, 260)
        dx, dy = np.cos(ang), np.sin(ang)
        rx = np.mod(xx - cx + N / 2, N) - N / 2; ry = np.mod(yy - cy + N / 2, N) - N / 2
        along = rx * dx + ry * dy; across = np.abs(-rx * dy + ry * dx)
        scratches = np.maximum(scratches, ((across < 0.9) & (np.abs(along) < L / 2)) * r.uniform(0.15, 0.5))
    h = 0.6 - dimple * 0.08 + fbm(63, 2.2) * 0.1 - scratches * 0.03
    # Patina: broad soft weathered zones streaked vertically, with a fine crusty edge.
    # Hammer dimples stay in the height only so they don't print as spots.
    drip = sample(fbm(65, 1.8), xx * 6.0, yy * 1.0)
    broad = fbm(64, 2.8)
    crust = fbm(69, 1.2)
    patina = smooth(0.6, 0.72, broad * 0.6 + drip * 0.3 + crust * 0.2) * 0.85
    metal_col = lerp(col((0.72, 0.46, 0.22)), col((0.48, 0.28, 0.13)), fbm(66, 2.4)[..., None])
    metal_col = lerp(metal_col, col((0.95, 0.78, 0.52)), scratches[..., None] * 0.35)
    a = lerp(metal_col, lerp(col((0.07, 0.20, 0.16)), col((0.20, 0.40, 0.32)), fbm(67, 1.5)[..., None]), patina[..., None])
    h = h + patina * 0.04
    rough = lerp(0.32 + fbm(68, 1.5) * 0.15 - scratches * 0.15, 0.8, patina)
    metal = 1 - patina
    save("Bronze", a, h, rough, metal, strength=5, ao_power=0.8)

# ---------------------------------------------------------------- basalt with glowing ichor cracks
def basalt():
    f1, f2, cid = voronoi(71, 6, 0.8)
    edge = f2 - f1
    crack = 1 - smooth(0, 6 + fbm(72, 2.0) * 6, edge)
    vesicles = (fbm(73, 0.6, lo=90) > 0.8).astype(np.float32)
    h = 0.6 + (1 - f1 / (N / 6)) * 0.12 + fbm(74, 1.8) * 0.15 - crack * 0.5 - vesicles * 0.05
    a = lerp(col((0.035, 0.038, 0.045)), col((0.09, 0.09, 0.10)), fbm(75, 2.0)[..., None])
    a = lerp(a, col((0.02, 0.06, 0.06)), crack[..., None])
    emissive = crack ** 1.5 * (0.6 + 0.4 * fbm(76, 2.0))
    rough = 0.75 + vesicles * 0.2 - crack * 0.3
    save("Basalt", a, h, rough, np.zeros_like(h), strength=16, emissive=emissive)

# ---------------------------------------------------------------- wood planks
def wood():
    planks = 5; pw = N // planks
    pid = np.minimum((xx // pw).astype(int), planks - 1)
    rid = rng(81).random(planks).astype(np.float32)
    lx = np.mod(xx, pw)
    gap = smooth(0, 4, np.minimum(lx, pw - 1 - lx))
    rings = np.sin((lx / pw * 6 + fbm(82, 2.4) * 4 + rid[pid] * 10) * 2 * np.pi + V * 2 * np.pi * 2) * 0.5 + 0.5
    grain = fbm(83, 1.0, lo=40, hi=None)
    streak = sample(fbm(84, 1.5), xx * 4.0, yy * 0.25)
    knots_f1, _, _ = voronoi(85, 4)
    knot = np.clip(1 - knots_f1 / 40, 0, 1) * (rng(86).random() > -1)
    h = gap * (0.6 + rings * 0.03 + streak * 0.05) - knot * 0.05
    a = lerp(col((0.30, 0.18, 0.09)), col((0.45, 0.28, 0.14)), (rings * 0.5 + streak * 0.5)[..., None])
    a = a * (0.8 + rid[pid][..., None] * 0.35)
    a = lerp(a, col((0.12, 0.07, 0.04)), (knot * 0.8)[..., None])
    a = lerp(col((0.05, 0.03, 0.02)), a, gap[..., None])
    rough = 0.72 + grain * 0.15
    save("Wood", a, h, rough, np.zeros_like(h), strength=8)

# ---------------------------------------------------------------- leather
def leather():
    f1, f2, cid = voronoi(91, 90, 1.0)
    cell = smooth(0, 3, f2 - f1)
    wr = sample(fbm(92, 1.8), xx * 0.5, yy * 2.0)
    h = cell * 0.08 + wr * 0.15 + fbm(93, 2.2) * 0.1
    a = lerp(col((0.07, 0.04, 0.025)), col((0.24, 0.14, 0.08)), (fbm(94, 2.0) * 0.5 + cell * 0.5)[..., None])
    rough = 0.55 + (1 - cell) * 0.25 + wr * 0.1
    save("Leather", a, h, rough, np.zeros_like(h), strength=10)

JOBS = dict(Marble=marble, Ashlar=ashlar, Rock=rock, Paving=paving, Ground=ground, Bronze=bronze, Basalt=basalt, Wood=wood, Leather=leather)
def black():
    Image.fromarray(np.zeros((8, 8), np.uint8)).save(os.path.join(OUT, "T_Black_E.png"))

if __name__ == "__main__":
    black()
    for name in (sys.argv[1:] or JOBS):
        JOBS[name]()
