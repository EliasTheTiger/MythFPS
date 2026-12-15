"""
Пепел Олимпа / MythFPS: materials of the "living world" layer (banners, birds).

Builds, under /Game/Myth/Materials/Life (the C++ looks there via MythLifeUtil::LifeMaterial):
  M_MythBanner  two-sided masked cloth (two-sided foliage shading, DefaultLit fallback): wind waves in
                world position offset (amplitude grows with the distance from the pole, driven by
                MPC_MythWorld WindStrength / WindDirection), folds shaded from the wave phase, a fine
                basket weave (roughness + normal), uneven dye, an original procedural border and rayed
                emblem per pantheon, burn-away dissolve with a glowing edge (parameter Burn 0..1).
  M_MythBird    two-sided wing material for instanced birds: the wing tips beat in world position
                offset (per-instance custom data 0 = flap amount, 1 = phase).

Run after Tools/SetupAssets.py (it creates MPC_MythWorld), from the project folder:
  UnrealEditor-Cmd.exe MythFPS.uproject -run=pythonscript -script="<abs path>/Tools/SetupLifeFX.py" -unattended -nop4 -nosplash -AllowCommandletRendering
or in the editor: Tools > Execute Python Script. Idempotent: existing assets are rebuilt in place.
Everything is math nodes and engine noise: no textures, no third-party assets.
"""
import unreal

ROOT = "/Game/Myth/Materials/Life"
WORLD_PARAMS = "/Game/Myth/Materials/MPC_MythWorld"
MEL = unreal.MaterialEditingLibrary
ASSETS = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary

MP = unreal.MaterialProperty


def log(msg):
    unreal.log("[MythLifeFX] " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as exc:  # property names differ slightly between engine versions
        unreal.log_warning("[MythLifeFX] cannot set %s.%s: %s" % (obj.get_class().get_name(), prop, exc))
        return False


def new_asset(name, asset_class, factory):
    path = "%s/%s" % (ROOT, name)
    if EAL.does_asset_exist(path):
        # Rebuild in place: deleting and re-creating fails while the package is still loaded.
        asset = EAL.load_asset(path)
        if isinstance(asset, unreal.Material):
            MEL.delete_all_material_expressions(asset)
        if asset is not None:
            return asset
    asset = ASSETS.create_asset(name, ROOT, asset_class, factory)
    if asset is None:
        raise RuntimeError("could not create " + path)
    return asset


class Graph(object):
    """Same tiny helper as Tools/SetupAssets.py: lays nodes out in columns and wires them by name."""

    def __init__(self, material):
        self.m = material
        self.y = 0

    def node(self, cls, x=-600, **props):
        self.y += 140
        expr = MEL.create_material_expression(self.m, cls, x, self.y)
        for key, value in props.items():
            try_set(expr, key, value)
        return expr

    def link(self, src, dst, dst_input="", src_output=""):
        if not MEL.connect_material_expressions(src, src_output, dst, dst_input):
            unreal.log_warning("[MythLifeFX] link failed %s -> %s.%s" % (src.get_class().get_name(), dst.get_class().get_name(), dst_input))

    def out(self, src, prop, src_output=""):
        if not MEL.connect_material_property(src, src_output, prop):
            unreal.log_warning("[MythLifeFX] output failed -> %s" % prop)

    # --- parameters and constants ---
    def scalar(self, name, value):
        return self.node(unreal.MaterialExpressionScalarParameter, -1400, parameter_name=name, default_value=value)

    def vector(self, name, rgb):
        return self.node(unreal.MaterialExpressionVectorParameter, -1400, parameter_name=name,
                         default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))

    def const(self, value):
        return self.node(unreal.MaterialExpressionConstant, -1200, r=value)

    def const3(self, rgb):
        return self.node(unreal.MaterialExpressionConstant3Vector, -1200, constant=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))

    def mpc(self, collection, name, fallback):
        if collection is None:
            return self.const(fallback) if isinstance(fallback, (int, float)) else self.const3(fallback)
        return self.node(unreal.MaterialExpressionCollectionParameter, -1400, collection=collection, parameter_name=name)

    # --- math ---
    def binary(self, cls, a, b):
        expr = self.node(cls)
        for pin, value in (("A", a), ("B", b)):
            if isinstance(value, (int, float)):
                try_set(expr, "const_" + pin.lower(), float(value))
            else:
                self.link(value, expr, pin)
        return expr

    def mul(self, a, b):
        return self.binary(unreal.MaterialExpressionMultiply, a, b)

    def add(self, a, b):
        return self.binary(unreal.MaterialExpressionAdd, a, b)

    def sub(self, a, b):
        return self.binary(unreal.MaterialExpressionSubtract, a, b)

    def div(self, a, b):
        return self.binary(unreal.MaterialExpressionDivide, a, b)

    def max(self, a, b):
        return self.binary(unreal.MaterialExpressionMax, a, b)

    def min(self, a, b):
        return self.binary(unreal.MaterialExpressionMin, a, b)

    def unary(self, cls, src, **props):
        expr = self.node(cls, **props)
        self.link(src, expr, "")
        return expr

    def sat(self, a):
        return self.unary(unreal.MaterialExpressionSaturate, a)

    def one_minus(self, a):
        return self.unary(unreal.MaterialExpressionOneMinus, a)

    def abs(self, a):
        return self.unary(unreal.MaterialExpressionAbs, a)

    def sine(self, a):
        return self.unary(unreal.MaterialExpressionSine, a, period=6.283185)

    def mask(self, a, r=False, g=False, b=False, alpha=False):
        return self.unary(unreal.MaterialExpressionComponentMask, a, r=r, g=g, b=b, a=alpha)

    def lerp(self, a, b, alpha):
        expr = self.node(unreal.MaterialExpressionLinearInterpolate)
        for pin, value in (("A", a), ("B", b)):
            if isinstance(value, (int, float)):
                try_set(expr, "const_" + pin.lower(), float(value))
            else:
                self.link(value, expr, pin)
        self.link(alpha, expr, "Alpha")
        return expr

    def append(self, a, b):
        expr = self.node(unreal.MaterialExpressionAppendVector)
        self.link(a, expr, "A")
        self.link(b, expr, "B")
        return expr

    def atan2(self, y, x):
        expr = self.node(unreal.MaterialExpressionArctangent2)
        self.link(y, expr, "Y")
        self.link(x, expr, "X")
        return expr

    def distance(self, a, b):
        expr = self.node(unreal.MaterialExpressionDistance)
        self.link(a, expr, "A")
        self.link(b, expr, "B")
        return expr

    def noise(self, position, levels=4, turbulence=False, out_min=0.0, out_max=1.0):
        expr = self.node(unreal.MaterialExpressionNoise, -900, scale=1.0, quality=1, levels=levels,
                         turbulence=turbulence, output_min=out_min, output_max=out_max, level_scale=2.0)
        try_set(expr, "noise_function", unreal.NoiseFunction.NOISEFUNCTION_GRADIENT_TEX)
        self.link(position, expr, "World Position")  # pin is "World Position" in UE 5.9
        return expr


def set_usage(material, instanced):
    try_set(material, "used_with_skeletal_mesh", False)
    try_set(material, "used_with_instanced_static_meshes", instanced)


def load_world_params():
    if EAL.does_asset_exist(WORLD_PARAMS):
        return EAL.load_asset(WORLD_PARAMS)
    unreal.log_warning("[MythLifeFX] MPC_MythWorld missing (run Tools/SetupAssets.py first): wind is constant")
    return None


def set_cloth_shading(m):
    """Two-sided lit cloth: foliage two-sided shading lets sun through the fabric (it glows with
    its dye from behind instead of going black); plain DefaultLit two-sided when unavailable."""
    model = getattr(unreal.MaterialShadingModel, "MSM_TWO_SIDED_FOLIAGE", None)
    if model is not None and try_set(m, "shading_model", model):
        return True
    model = getattr(unreal.MaterialShadingModel, "MSM_DEFAULT_LIT", None)
    if model is not None:
        try_set(m, "shading_model", model)
    return False


def make_banner(world_params):
    m = new_asset("M_MythBanner", unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_MASKED)
    try_set(m, "two_sided", True)
    try_set(m, "opacity_mask_clip_value", 0.333)
    try_set(m, "tangent_space_normal", True)
    foliage = set_cloth_shading(m)
    set_usage(m, instanced=False)
    g = Graph(m)

    # Parameter names are the ones AMythBanner::ApplyLook sets (MythLifeBanner.cpp): keep in sync.
    field = g.vector("FieldColor", (0.2, 0.035, 0.22))
    trim = g.vector("TrimColor", (0.85, 0.62, 0.2))
    emblem_color = g.vector("EmblemColor", (0.92, 0.7, 0.25))
    rays = g.scalar("Rays", 16.0)
    pattern = g.scalar("Pattern", 0.0)
    aspect = g.scalar("Aspect", 0.45)            # width / length
    cloth_length = g.scalar("ClothLength", 320.0)
    amplitude = g.scalar("WaveAmplitude", 18.0)   # cm at the hem
    frequency = g.scalar("WaveFrequency", 2.0)    # waves along the cloth
    exposure = g.scalar("WindExposure", 1.0)
    flutter = g.scalar("Flutter", 1.0)
    burn = g.scalar("Burn", 0.0)
    seed = g.scalar("Seed", 0.0)
    thread = g.scalar("ThreadSize", 1.4)          # cm per weave cell
    fold_shade = g.scalar("FoldShade", 0.28)      # darkening in the wave troughs

    uv = g.node(unreal.MaterialExpressionTextureCoordinate, -1600, coordinate_index=0)
    u = g.mask(uv, r=True)
    v = g.mask(uv, g=True)  # 0 at the pole, 1 at the hem
    time = g.node(unreal.MaterialExpressionTime, -1600)

    # Cloth-space position in cm (stable on the moving cloth, unlike the world position).
    width_cm = g.mul(aspect, cloth_length)
    su = g.mul(u, width_cm)
    sv = g.mul(v, cloth_length)
    cloth_pos = g.append(g.append(su, sv), g.mul(seed, 37.0))

    # --- Wind waves (vertex shader): travelling waves whose amplitude grows away from the pole ---
    # Only vertex-safe inputs here (UV, Time, MPC, vertex normal); the pixel shader gets the wave
    # state through a VertexInterpolator (same pattern as the M_MythBird fix, commit 65bd544).
    strength = g.mpc(world_params, "WindStrength", 0.35)
    direction = g.mpc(world_params, "WindDirection", (0.9, 0.3, 0.0))
    reach = g.add(g.mul(g.mul(v, v), 0.7), g.mul(v, 0.3))
    speed = g.add(g.mul(strength, 2.0), 3.0)
    phase = g.add(g.sub(g.mul(time, speed), g.mul(g.mul(v, frequency), 6.283185)), g.add(g.mul(u, 1.7), seed))
    wave = g.add(g.sine(phase), g.mul(g.sine(g.mul(phase, 2.3)), 0.35))
    amp = g.mul(g.mul(amplitude, g.add(strength, 0.35)), g.mul(exposure, flutter))
    normal = g.node(unreal.MaterialExpressionVertexNormalWS, -1600)
    ripple = g.mul(normal, g.mul(g.mul(wave, amp), reach))
    lean_len = g.mul(g.mul(g.mul(strength, reach), g.mul(cloth_length, 0.12)), exposure)
    lean = g.append(g.mul(g.mask(direction, r=True, g=True), lean_len), g.const(0.0))
    wpo = g.add(ripple, lean)

    # Surface slope along the cloth (d offset / d length): tilts the shading normal so the folds read.
    cos_phase = g.sine(g.add(phase, 1.570796))
    slope = g.div(g.mul(g.mul(g.mul(cos_phase, amp), reach), g.mul(frequency, 6.283185)), g.max(cloth_length, 1.0))
    wave_state = g.append(g.append(g.mul(wave, reach), slope), reach)
    wave_ps = g.node(unreal.MaterialExpressionVertexInterpolator, -1200)
    g.link(wave_state, wave_ps)
    fold_wave = g.mask(wave_ps, r=True)
    fold_slope = g.mask(wave_ps, g=True)

    # --- Emblem: rays around a ring and a disc (ray count per pantheon), measured in widths ---
    ny = g.div(v, aspect)
    cy = g.div(g.const(0.3), aspect)
    dx = g.sub(u, 0.5)
    dy = g.sub(ny, cy)
    r = g.distance(g.append(u, ny), g.append(g.const(0.5), cy))
    angle = g.atan2(dy, dx)
    ray_wave = g.sine(g.add(g.mul(angle, rays), g.mul(pattern, 0.13)))  # sine period is 2 pi: "Rays" lobes
    ray_mask = g.mul(g.sat(g.mul(g.sub(ray_wave, 0.35), 3.0)),
                     g.mul(g.sat(g.mul(g.sub(0.34, r), 40.0)), g.sat(g.mul(g.sub(r, 0.13), 40.0))))
    ring = g.sat(g.one_minus(g.mul(g.abs(g.sub(r, 0.25)), 45.0)))
    disc = g.sat(g.mul(g.sub(0.1, r), 60.0))
    emblem = g.max(g.max(ring, disc), ray_mask)
    # Dark stitched outline around the whole emblem so it reads on light and dark fields alike.
    halo = g.mul(g.sat(g.mul(g.sub(0.37, r), 40.0)), g.sat(g.mul(g.sub(r, 0.345), 40.0)))

    # --- Border: solid edge band, a thin inner line and a slanted hatch band between them ---
    edge_u = g.min(u, g.one_minus(u))
    edge_v = g.div(g.min(v, g.one_minus(v)), aspect)
    edge = g.min(edge_u, edge_v)
    band = g.sat(g.mul(g.sub(0.07, edge), 100.0))
    line = g.sat(g.one_minus(g.mul(g.abs(g.sub(edge, 0.115)), 120.0)))
    hatch_zone = g.mul(g.sat(g.mul(g.sub(0.1, edge), 100.0)), g.sat(g.mul(g.sub(edge, 0.075), 100.0)))
    hatch = g.mul(hatch_zone, g.sat(g.mul(g.sine(g.mul(g.add(u, ny), 60.0)), 4.0)))
    trim_mask = g.max(g.max(band, line), hatch)
    embroidery = g.max(trim_mask, emblem)  # gold / dyed thread: a bit glossier than the field

    # --- Weave: a fine basket weave (warp x weft) plus uneven dye, all in cloth space ---
    cell = g.div(6.283185, g.max(thread, 0.2))
    warp = g.sine(g.mul(su, cell))
    weft = g.sine(g.mul(sv, cell))
    weave = g.add(g.mul(g.mul(warp, weft), 0.5), 0.5)          # 0..1 over-under pattern
    dye = g.noise(g.mul(cloth_pos, 0.04), levels=3)              # blotchy dye, ~25 cm patches
    slub = g.noise(g.mul(cloth_pos, 0.35), levels=2)             # thread thickness variation
    fibre = g.add(g.add(g.mul(dye, 0.22), g.mul(slub, 0.1)), g.add(g.mul(weave, 0.08), 0.8))
    # Sun-faded toward the hem, richer near the pole.
    fade = g.sub(1.0, g.mul(v, 0.12))
    design = g.lerp(g.lerp(field, trim, trim_mask), emblem_color, emblem)
    design = g.lerp(design, g.mul(field, 0.25), g.mul(halo, 0.85))
    # Folds: the troughs of the wave sit a little in their own shade.
    fold = g.sub(1.0, g.mul(g.sat(g.mul(fold_wave, -0.75)), fold_shade))
    cloth = g.mul(g.mul(design, fibre), g.mul(fade, fold))

    # --- Burn-away: the fire eats upward from the hem along a noisy front ---
    n = g.noise(g.mul(cloth_pos, 0.02), levels=3)
    burn_field = g.add(g.mul(n, 0.35), g.mul(g.one_minus(v), 0.65))
    diff = g.sub(burn_field, g.mul(burn, 1.15))
    burning = g.sat(g.mul(burn, 30.0))
    char = g.mul(g.sat(g.one_minus(g.mul(diff, 6.0))), burning)
    glow = g.mul(g.sat(g.one_minus(g.mul(g.abs(diff), 20.0))), burning)
    base = g.lerp(cloth, g.const3((0.015, 0.012, 0.01)), char)
    emissive = g.mul(g.const3((1.0, 0.35, 0.06)), g.mul(glow, 25.0))

    # Hem cut: a shallow notch in the middle of the hem (tails at the corners).
    notch = g.sat(g.mul(g.sub(g.add(g.mul(g.abs(dx), 0.2), 0.9), v), 200.0))
    opacity = g.min(notch, g.sat(g.add(g.mul(diff, 30.0), 0.5)))

    # Tangent-space normal: weave bumps (derivatives of the warp/weft waves) + the fold slope.
    bump_x = g.mul(g.mul(g.sine(g.add(g.mul(su, cell), 1.570796)), weft), 0.12)
    bump_y = g.add(g.mul(g.mul(warp, g.sine(g.add(g.mul(sv, cell), 1.570796))), 0.12), g.mul(fold_slope, -0.6))
    tnormal = g.unary(unreal.MaterialExpressionNormalize, g.append(g.append(bump_x, bump_y), g.const(1.0)))

    roughness = g.sub(g.add(g.mul(weave, 0.1), 0.86), g.mul(embroidery, 0.3))   # ~0.9 wool, ~0.6 thread
    roughness = g.lerp(roughness, 1.0, char)
    specular = g.add(g.mul(embroidery, 0.25), 0.3)

    g.out(base, MP.MP_BASE_COLOR)
    g.out(roughness, MP.MP_ROUGHNESS)
    g.out(specular, MP.MP_SPECULAR)
    g.out(tnormal, MP.MP_NORMAL)
    g.out(g.sub(1.0, g.mul(g.sat(g.mul(fold_wave, -0.75)), 0.35)), MP.MP_AMBIENT_OCCLUSION)
    g.out(emissive, MP.MP_EMISSIVE_COLOR)
    g.out(opacity, MP.MP_OPACITY_MASK)
    g.out(wpo, MP.MP_WORLD_POSITION_OFFSET)
    if foliage:
        # Light through the fabric: the dye seen against the sun (no subsurface = black backs).
        g.out(g.mul(g.lerp(design, g.mul(field, 0.2), char), 0.55), MP.MP_SUBSURFACE_COLOR)
    return m


def make_bird():
    m = new_asset("M_MythBird", unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "two_sided", True)
    set_usage(m, instanced=True)
    g = Graph(m)
    color = g.vector("Color", (0.025, 0.024, 0.03))
    rate = g.scalar("FlapRate", 3.2)       # beats per second
    lift = g.scalar("FlapHeight", 16.0)    # cm at the tip
    flap = g.node(unreal.MaterialExpressionPerInstanceCustomData, -1600, data_index=0)
    phase = g.node(unreal.MaterialExpressionPerInstanceCustomData, -1600, data_index=1)
    local = g.node(unreal.MaterialExpressionPreSkinnedPosition, -1600)  # wing box: span along local Y (+-50)
    time = g.node(unreal.MaterialExpressionTime, -1600)

    span = g.sat(g.div(g.abs(g.mask(local, g=True)), 50.0))
    beat = g.sine(g.mul(g.add(g.mul(time, rate), phase), 6.283185))
    rise = g.mul(g.mul(g.mul(beat, g.mul(span, span)), lift), flap)
    wpo = g.mul(g.const3((0.0, 0.0, 1.0)), rise)

    # Darker roots, glossy blue-black sheen toward the tips, a few streaks.
    world = g.node(unreal.MaterialExpressionWorldPosition, -1600)
    streak = g.noise(g.mul(world, 0.4), levels=2)
    # PreSkinnedPosition exists only in the vertex shader: hand the span to the pixel
    # shader through a vertex interpolator (used directly, the SM5/SM6 compile fails and
    # the birds render with the default material).
    span_ps = g.node(unreal.MaterialExpressionVertexInterpolator, -1200)
    g.link(span, span_ps)
    base = g.mul(color, g.add(g.mul(span_ps, 0.6), g.add(g.mul(streak, 0.3), 0.6)))
    g.out(base, MP.MP_BASE_COLOR)
    g.out(g.const(0.55), MP.MP_ROUGHNESS)
    g.out(g.const(0.4), MP.MP_SPECULAR)
    g.out(wpo, MP.MP_WORLD_POSITION_OFFSET)
    return m


def main():
    if not EAL.does_directory_exist(ROOT):
        EAL.make_directory(ROOT)
    world = load_world_params()
    built = [make_banner(world), make_bird()]
    for material in built:
        MEL.layout_material_expressions(material)
        MEL.recompile_material(material)
        EAL.save_loaded_asset(material)
        log("built " + material.get_path_name())
    log("done: %d materials in %s" % (len(built), ROOT))


main()
