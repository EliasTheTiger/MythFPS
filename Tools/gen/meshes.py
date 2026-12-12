"""Procedural architecture, rocks and terrain for MythFPS. Writes OBJ (cm, Z up, X forward)."""
import numpy as np, os, math, json

OUT = os.path.join(os.path.dirname(__file__), "..", "..", "Art", "Meshes")
os.makedirs(OUT, exist_ok=True)
MANIFEST = {}

class Mesh:
    def __init__(self):
        self.v = []; self.n = []; self.uv = []; self.f = []
    def add(self, verts, normals, uvs, tris):
        base = len(self.v)
        self.v.extend(map(tuple, verts)); self.n.extend(map(tuple, normals)); self.uv.extend(map(tuple, uvs))
        self.f.extend([(a + base, b + base, c + base) for a, b, c in tris])
    def grid(self, P, Nrm, UV, wrap_u=False):
        """P: (rows, cols, 3) surface; triangles between neighbours."""
        R, C = P.shape[:2]
        tris = []
        for r in range(R - 1):
            for c in range(C - 1):
                a = r * C + c; b = a + 1; d = a + C; e = d + 1
                tris += [(a, d, b), (b, d, e)]
        self.add(P.reshape(-1, 3), Nrm.reshape(-1, 3), UV.reshape(-1, 2), tris)
    def fix_winding(self):
        """Make every triangle face along its vertex normals."""
        v = np.array(self.v); n = np.array(self.n); f = np.array(self.f)
        fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
        avg = n[f].sum(1)
        flip = (fn * avg).sum(1) < 0
        f[flip] = f[flip][:, [0, 2, 1]]
        self.f = [tuple(x) for x in f]
    def write(self, name, note=""):
        self.fix_winding()
        v = np.array(self.v)
        path = os.path.join(OUT, name + ".obj")
        with open(path, "w") as fh:
            fh.write(f"# MythFPS procedural mesh {name}. Units cm, Z up, X forward.\n")
            for x, y, z in self.v: fh.write(f"v {x:.3f} {y:.3f} {z:.3f}\n")
            for x, y in self.uv: fh.write(f"vt {x:.4f} {y:.4f}\n")
            for x, y, z in self.n: fh.write(f"vn {x:.4f} {y:.4f} {z:.4f}\n")
            for a, b, c in self.f:
                # Standard OBJ: counter-clockwise seen from outside.
                fh.write(f"f {a+1}/{a+1}/{a+1} {b+1}/{b+1}/{b+1} {c+1}/{c+1}/{c+1}\n")
        MANIFEST[name] = dict(tris=len(self.f), min=v.min(0).round(1).tolist(), max=v.max(0).round(1).tolist(), note=note)
        print(f"{name}: {len(self.f)} tris, bounds {v.min(0).round(1)} .. {v.max(0).round(1)}")

def normalize(a):
    return a / np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1e-9)

def surface_normals(P, wrap_u=False):
    du = np.gradient(P, axis=1); dv = np.gradient(P, axis=0)
    if wrap_u:
        du = (np.roll(P, -1, 1) - np.roll(P, 1, 1)) * 0.5
    return normalize(np.cross(du, dv))

def noise3(p, seed, octaves=4, freq=1.0):
    """Cheap smooth 3D noise: sum of random oriented sine waves."""
    r = np.random.default_rng(seed)
    out = np.zeros(p.shape[:-1])
    amp = 1.0
    for o in range(octaves):
        for _ in range(6):
            d = normalize(r.standard_normal(3)); ph = r.uniform(0, 6.28)
            out += amp * np.sin((p @ d) * freq * (2 ** o) + ph) / 6
        amp *= 0.5
    return out

# ---------------------------------------------------------------- rounded box (all blocks, walls, steps)
def rounded_box(name, size=(100, 100, 100), radius=4.0, seg=10, chip=0.0, seed=0):
    half = np.array(size, float) / 2; inner = half - radius
    m = Mesh()
    faces = [((0, 1, 2), 1), ((0, 1, 2), -1), ((1, 2, 0), 1), ((1, 2, 0), -1), ((2, 0, 1), 1), ((2, 0, 1), -1)]
    t = np.linspace(-1, 1, seg + 1)
    # denser near edges so the bevel is smooth
    t = np.sign(t) * (np.abs(t) ** 0.6)
    for (a, b, c), s in faces:
        G = np.zeros((seg + 1, seg + 1, 3))
        U, V = np.meshgrid(t, t)
        G[..., a] = U * (half[a] + 0.0); G[..., b] = V * half[b]; G[..., c] = s * half[c]
        cl = np.clip(G, -inner, inner)
        d = normalize(G - cl)
        P = cl + d * radius
        if chip > 0:
            P += d * noise3(P / 60.0, seed, 3)[..., None] * chip
        Nrm = d if chip == 0 else None
        if Nrm is None:
            Nrm = surface_normals(P)
            if np.mean((Nrm * d).sum(-1)) < 0: Nrm = -Nrm
        UV = np.stack([P[..., a] / 100.0, P[..., b] / 100.0], -1)
        m.grid(P, Nrm, UV)
    m.write(name, f"rounded box {size}")

# ---------------------------------------------------------------- lathe (column parts)
def lathe(m, profile, segs=48, radius_fn=None, v_scale=0.01):
    """profile: list of (r, z). radius_fn(theta, z, r) -> r'."""
    prof = np.array(profile, float)
    th = np.linspace(0, 2 * np.pi, segs + 1)
    R = prof[:, 0][:, None] * np.ones_like(th)[None, :]
    Z = prof[:, 1][:, None] * np.ones_like(th)[None, :]
    if radius_fn is not None:
        R = radius_fn(th[None, :], Z, R)
    P = np.stack([R * np.cos(th), R * np.sin(th), Z], -1)
    Nrm = surface_normals(P)
    # orient outward
    out = normalize(np.stack([np.cos(th) * np.ones_like(Z), np.sin(th) * np.ones_like(Z), np.zeros_like(Z)], -1))
    s = np.sign((Nrm * out).sum(-1).mean()) or 1
    Nrm = Nrm * s
    # make the seam use identical normals
    Nrm[:, -1] = Nrm[:, 0]
    arc = np.cumsum(np.r_[0, np.linalg.norm(np.diff(prof, axis=0), axis=1)])
    UV = np.stack([th[None, :] / (2 * np.pi) * np.ones_like(Z) * (2 * np.pi * prof[:, 0].mean() / 100.0), arc[:, None] * v_scale * np.ones_like(th)[None, :]], -1)
    m.grid(P, Nrm, UV)

def disc(m, r, z, up, segs=48, radius_fn=None):
    th = np.linspace(0, 2 * np.pi, segs, endpoint=False)
    rr = np.full_like(th, r) if radius_fn is None else radius_fn(th, np.full_like(th, z), np.full_like(th, r))
    ring = np.stack([rr * np.cos(th), rr * np.sin(th), np.full_like(th, z)], -1)
    verts = np.vstack([[0, 0, z], ring])
    nrm = np.tile([0, 0, 1 if up else -1], (segs + 1, 1))
    uv = verts[:, :2] / 100.0
    tris = [(0, 1 + i, 1 + (i + 1) % segs) for i in range(segs)]
    m.add(verts, nrm, uv, tris)

def fluted(theta, z, r, flutes=20, depth=0.06, height=100.0, entasis=0.0):
    f = np.abs(np.sin(theta * flutes / 2))           # 0 at arrises, 1 mid-flute
    k = 1 - entasis * (z / height) ** 1.6           # taper toward the top
    return r * k * (1 - depth * f ** 0.7)

def column_shaft():
    m = Mesh()
    H = 100.0
    zs = np.linspace(0, H, 9)
    prof = [(50.0, z) for z in zs]
    fn = lambda th, z, r: fluted(th, z, r, 20, 0.07, H, 0.0)
    lathe(m, prof, segs=160, radius_fn=fn)
    disc(m, 50, 0, False, 160, lambda th, z, r: fluted(th, z, r, 20, 0.07, H))
    disc(m, 50, H, True, 160, lambda th, z, r: fluted(th, z, r, 20, 0.07, H))
    m.write("SM_ColumnShaft", "fluted drum, radius 50, height 100 (scale Z for height)")

def column_broken():
    m = Mesh()
    H = 100.0
    th = np.linspace(0, 2 * np.pi, 161)
    rng = np.random.default_rng(5)
    jag = 1 + 0.25 * np.sin(th * 2 + 1) + 0.12 * np.sin(th * 5 + 2) + 0.06 * np.sin(th * 13)
    top = H * (0.75 + 0.25 * (jag - jag.min()) / (jag.max() - jag.min()))
    rows = 10
    P = np.zeros((rows, len(th), 3))
    for i in range(rows):
        z = top * i / (rows - 1)
        r = fluted(th, z, 50.0, 20, 0.07, H)
        P[i] = np.stack([r * np.cos(th), r * np.sin(th), z], -1)
    Nrm = surface_normals(P); out = np.stack([np.cos(th), np.sin(th), np.zeros_like(th)], -1)
    if (Nrm * out).sum(-1).mean() < 0: Nrm = -Nrm
    Nrm[:, -1] = Nrm[:, 0]
    UV = np.stack([np.tile(th / (2 * np.pi) * 3.1, (rows, 1)), P[..., 2] / 100], -1)
    m.grid(P, Nrm, UV)
    disc(m, 50, 0, False, 160, lambda t, z, r: fluted(t, z, r, 20, 0.07, H))
    # rough broken top: radial grid displaced by noise
    rings = 8
    T = np.zeros((rings, len(th), 3))
    for i in range(rings):
        f = 1 - i / (rings - 1)
        r = fluted(th, top, 50.0, 20, 0.07, H) * f
        z = top - (1 - f) * 8 + noise3(np.stack([np.cos(th) * f, np.sin(th) * f, np.zeros_like(th)], -1) * 3, 7, 3) * 6 * (1 - abs(f - 0.5) * 2 + 0.3)
        T[i] = np.stack([r * np.cos(th), r * np.sin(th), z], -1)
    Nt = surface_normals(T)
    if Nt[..., 2].mean() < 0: Nt = -Nt
    m.grid(T, Nt, T[..., :2] / 100)
    m.write("SM_ColumnBroken", "broken fluted drum, radius 50, max height 100")

def column_capital():
    m = Mesh()
    # necking ring, echinus (cushion) and a square abacus
    prof = [(46, 0), (48, 2), (48, 6), (45, 7), (45, 10), (47, 11), (52, 14), (60, 19), (68, 24), (72, 28), (72, 30)]
    lathe(m, prof, segs=96)
    disc(m, 46, 0, False, 96)
    m.write("SM_CapitalEchinus", "capital cushion, base radius 46, top radius 72, height 30")
    rounded_box("SM_CapitalAbacus", (150, 150, 22), 2.5, 8)

def column_base():
    m = Mesh()
    prof = [(66, 0), (66, 8), (64, 9), (60, 11), (58, 14), (60, 17), (61, 19), (58, 21), (54, 22), (52, 24), (50, 26)]
    lathe(m, prof, segs=96)
    disc(m, 66, 0, False, 96); disc(m, 50, 26, True, 96)
    m.write("SM_ColumnBase", "attic base with torus mouldings, radius 66, height 26")

def amphora():
    m = Mesh()
    prof = [(0.1, 0), (9, 0), (11, 2), (10, 5), (14, 10), (22, 22), (27, 36), (28, 46), (26, 58), (20, 70), (12, 79), (7.5, 84),
            (7, 92), (9.5, 95), (10, 98), (8, 99.5), (6.5, 99), (6.2, 95)]
    lathe(m, prof, segs=48)
    disc(m, 0.1, 0, False, 48)
    # two handles: bent tubes from shoulder to neck
    for side in (-1, 1):
        t = np.linspace(0, 1, 16)
        path = np.stack([np.zeros_like(t), side * (8 + 18 * np.sin(t * np.pi) ** 0.7 + 6 * t), 72 + 22 * t], -1)
        ring = np.linspace(0, 2 * np.pi, 13)
        P = np.zeros((len(t), len(ring), 3))
        for i in range(len(t)):
            tan = path[min(i + 1, len(t) - 1)] - path[max(i - 1, 0)]; tan /= np.linalg.norm(tan)
            a = np.cross(tan, [1, 0, 0]); a /= np.linalg.norm(a); b = np.cross(tan, a)
            P[i] = path[i] + 2.2 * (np.cos(ring)[:, None] * a + np.sin(ring)[:, None] * b)
        Nrm = normalize(P - path[:, None, :])
        UV = np.stack(np.meshgrid(ring / 6.28, t), -1)
        m.grid(P, Nrm, UV)
    m.write("SM_Amphora", "clay amphora 100 tall, pivot at the foot")

# ---------------------------------------------------------------- extruded profiles
def ear_clip(poly):
    pts = list(range(len(poly))); tris = []
    def area(a, b, c):
        return (poly[b][0] - poly[a][0]) * (poly[c][1] - poly[a][1]) - (poly[c][0] - poly[a][0]) * (poly[b][1] - poly[a][1])
    sign = 1 if sum(area(0, i, i + 1) for i in range(1, len(poly) - 1)) > 0 else -1
    guard = 0
    while len(pts) > 3 and guard < 10000:
        guard += 1
        for i in range(len(pts)):
            a, b, c = pts[i - 1], pts[i], pts[(i + 1) % len(pts)]
            if area(a, b, c) * sign <= 1e-9: continue
            inside = False
            for p in pts:
                if p in (a, b, c): continue
                d1 = area(a, b, p) * sign; d2 = area(b, c, p) * sign; d3 = area(c, a, p) * sign
                if d1 > 0 and d2 > 0 and d3 > 0: inside = True; break
            if inside: continue
            tris.append((a, b, c)); pts.pop(i); break
    tris.append(tuple(pts))
    return tris

def extrude(name, profile, length=100.0, note=""):
    """profile: closed polygon in (y, z); extruded along X from -L/2..L/2, hard edges."""
    m = Mesh(); P = np.array(profile, float); n = len(P)
    for i in range(n):
        a, b = P[i], P[(i + 1) % n]
        e = b - a; nrm = normalize(np.array([0, e[1], -e[0]]))
        verts = np.array([[-length / 2, a[0], a[1]], [length / 2, a[0], a[1]], [length / 2, b[0], b[1]], [-length / 2, b[0], b[1]]])
        uv = np.array([[0, 0], [length / 100, 0], [length / 100, np.linalg.norm(e) / 100], [0, np.linalg.norm(e) / 100]])
        m.add(verts, np.tile(nrm, (4, 1)), uv, [(0, 1, 2), (0, 2, 3)])
    tris = ear_clip([tuple(p) for p in P])
    for sx in (-1, 1):
        verts = np.column_stack([np.full(n, sx * length / 2), P[:, 0], P[:, 1]])
        m.add(verts, np.tile([sx, 0, 0], (n, 1)), P / 100.0, tris)
    m.write(name, note)

def entablature():
    # architrave (two fasciae), frieze, cornice with drip moulding; facing +Y; height 120, depth 70
    prof = [(-35, 0), (30, 0), (30, 22), (33, 24), (33, 44), (36, 46), (36, 50), (30, 50), (30, 86), (34, 88), (40, 90), (52, 96),
            (55, 100), (55, 110), (50, 112), (50, 114), (-35, 114)]
    extrude("SM_Entablature", prof, 100.0, "temple entablature, 100 long (X), facing +Y, height 114")
    # stepped stylobate edge (three steps) for platforms and the temple crepidoma
    steps = [(-40, 0), (40, 0), (40, 18), (25, 18), (25, 36), (10, 36), (10, 54), (-40, 54)]
    extrude("SM_Crepidoma", steps, 100.0, "three steps facing +Y, 100 long, 54 high")
    # pediment: triangle with raking cornice lip, facing +Y (depth along Y)
    ped = [(-60, 0), (60, 0), (0, 32)]
    m = Mesh()
    rounded_box("SM_PedimentBeam", (100, 12, 8), 1.5, 6)

def pediment():
    """Triangular gable 100 wide (Y), 30 high, 40 deep (X) with a framing cornice; facing +X."""
    m = Mesh()
    W, Hh, D = 100.0, 30.0, 40.0
    tri = np.array([(-W / 2, 0), (W / 2, 0), (0, Hh)])
    # prism faces
    for sx in (-1, 1):
        verts = np.column_stack([np.full(3, sx * D / 2), tri[:, 0], tri[:, 1]])
        m.add(verts, np.tile([sx, 0, 0], (3, 1)), tri / 100.0, [(0, 1, 2)])
    for i in range(3):
        a, b = tri[i], tri[(i + 1) % 3]
        e = b - a; nrm = normalize(np.array([0, e[1], -e[0]]))
        verts = np.array([[-D / 2, a[0], a[1]], [D / 2, a[0], a[1]], [D / 2, b[0], b[1]], [-D / 2, b[0], b[1]]])
        m.add(verts, np.tile(nrm, (4, 1)), np.array([[0, 0], [D / 100, 0], [D / 100, 1], [0, 1]]), [(0, 1, 2), (0, 2, 3)])
    m.write("SM_Pediment", "gable 100 wide (Y), 30 high, 40 deep (X)")

# ---------------------------------------------------------------- rocks
def icosphere(sub):
    t = (1 + 5 ** 0.5) / 2
    V = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    F = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8),
         (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    V = [np.array(v, float) / np.linalg.norm(v) for v in V]
    for _ in range(sub):
        cache = {}; F2 = []
        def mid(a, b):
            k = (min(a, b), max(a, b))
            if k not in cache:
                p = V[a] + V[b]; V.append(p / np.linalg.norm(p)); cache[k] = len(V) - 1
            return cache[k]
        for a, b, c in F:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            F2 += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        F = F2
    return np.array(V), np.array(F)

def rock(name, seed, size=(100, 80, 60), sub=4, flat_bottom=True):
    V, F = icosphere(sub)
    d = noise3(V * 1.6, seed, 5)
    # faceted look: quantize along a few planes (cleavage)
    r = np.random.default_rng(seed)
    planes = normalize(r.standard_normal((7, 3)))
    cut = np.ones(len(V))
    for p in planes:
        off = r.uniform(0.55, 0.85)
        dist = V @ p
        cut = np.minimum(cut, np.where(dist > off, off / np.maximum(dist, 1e-6), 1.0))
    P = V * (cut * (1 + 0.18 * d))[:, None] * (np.array(size) / 2)
    if flat_bottom:
        P[:, 2] = np.maximum(P[:, 2], -size[2] * 0.35)
    P[:, 2] -= P[:, 2].min()
    # vertex normals
    fn = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
    vn = np.zeros_like(P)
    for i in range(3): np.add.at(vn, F[:, i], fn)
    vn = normalize(vn)
    uv = np.column_stack([P[:, 0] + P[:, 2] * 0.5, P[:, 1] + P[:, 2] * 0.5]) / 100.0
    m = Mesh(); m.add(P, vn, uv, [tuple(f) for f in F]); m.write(name, f"rock ~{size}, pivot at bottom centre")

# ---------------------------------------------------------------- terrain around the plateau
def terrain():
    """Plateau 9200x6200 flat at z=0 (inside the walls), rolling ash hills and mountains outside."""
    S = 60000.0; n = 241
    x = np.linspace(-S / 2, S / 2, n)
    X, Y = np.meshgrid(x, x)
    # distance outside the plateau rectangle (with margin under the walls)
    dx = np.maximum(np.abs(X) - 4800, 0); dy = np.maximum(np.abs(Y) - 3300, 0)
    d = np.sqrt(dx ** 2 + dy ** 2)
    P3 = np.stack([X / 9000, Y / 9000, np.zeros_like(X)], -1)
    hills = noise3(P3, 3, 5) * 0.5 + 0.5
    ridge = 1 - np.abs(noise3(P3 * 0.6, 9, 4))
    # a gorge right outside the walls (the cliff-top), then rising mountains
    gorge = -2600 * np.exp(-((d - 2200) / 1500) ** 2) * (d > 0)
    mountains = np.clip((d - 3000) / 20000, 0, 1) ** 1.3 * (6000 * ridge + 2500 * hills)
    Z = np.where(d <= 0, -2.0, gorge + mountains + hills * 300 * np.clip(d / 3000, 0, 1) - 2.0)
    P = np.stack([X, Y, Z], -1)
    Nrm = surface_normals(P)
    if Nrm[..., 2].mean() < 0: Nrm = -Nrm
    UV = np.stack([X / 400.0, Y / 400.0], -1)
    m = Mesh(); m.grid(P, Nrm, UV); m.write("SM_Terrain", "600 m terrain, plateau flat at z=-2 inside |x|<4800 |y|<3300")

if __name__ == "__main__":
    rounded_box("SM_Block", (100, 100, 100), 3.0, 10)
    rounded_box("SM_BlockChipped", (100, 100, 100), 5.0, 14, chip=4.0, seed=3)
    column_shaft(); column_broken(); column_capital(); column_base()
    entablature(); pediment(); amphora()
    for i, sz in enumerate([(120, 100, 80), (200, 150, 120), (90, 70, 110), (300, 220, 160)]):
        rock(f"SM_Rock{i+1}", 100 + i, sz)
    terrain()
    with open(os.path.join(OUT, "manifest.json"), "w") as fh:
        json.dump(MANIFEST, fh, indent=1)
