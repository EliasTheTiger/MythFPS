"""
Пепел Олимпа / MythFPS: weather and water materials for AMythWeatherFX and AMythWaterBody
(Source/MythFPS/World/Ambient). Creates under /Game/Myth/Materials/FX:

  M_MythRain          rain / ash curtains on vertical quads (streaks from scrolling noise)
  M_MythAmbientMote   rain drops, ash flakes, dust motes, fireflies: instances wrapped
                      around the camera entirely in the vertex shader (no CPU per instance)
  M_MythSplash        splash rings (looping on instances, or one-shot via "Progress")
  M_MythWater         animated water: two panning normal maps, rain ripples, depth tint

Also adds the scalars "Wetness" and "RainIntensity" to MPC_MythWorld if missing
(AMythEnvironmentDirector writes them) and imports Art/Textures/T_WaterNormal_N.png if
SetupArt.py has not done it yet. Run after SetupAssets.py and SetupArt.py:
  UnrealEditor-Cmd.exe MythFPS.uproject -run=pythonscript -script="<abs path>/Tools/SetupWeatherFX.py" -unattended -nop4 -nosplash -AllowCommandletRendering
or in the editor: Tools > Execute Python Script. Idempotent: existing assets are rebuilt.

Without these materials the game still runs: rain falls back to a few CPU-moved tinted
cubes, water to a dark glossy plane.
"""
import os
import unreal

ROOT = "/Game/Myth/Materials/FX"
MPC_PATH = "/Game/Myth/Materials/MPC_MythWorld"
TEX_ROOT = "/Game/Myth/Textures"
WATER_NORMAL = "T_WaterNormal_N"

MEL = unreal.MaterialEditingLibrary
ASSETS = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty


def log(msg):
    unreal.log("[MythWeatherFX] " + msg)


def warn(msg):
    unreal.log_warning("[MythWeatherFX] " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as exc:  # property names differ slightly between engine versions
        warn("cannot set %s.%s: %s" % (obj.get_class().get_name(), prop, exc))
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
    """Copy of the helper in SetupAssets.py (scripts run standalone, no shared imports)."""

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
            warn("link failed %s -> %s.%s" % (src.get_class().get_name(), dst.get_class().get_name(), dst_input))

    def out(self, src, prop, src_output=""):
        if not MEL.connect_material_property(src, src_output, prop):
            warn("output failed -> %s" % prop)

    # --- parameters and constants ---
    def scalar(self, name, value):
        return self.node(unreal.MaterialExpressionScalarParameter, -1400, parameter_name=name, default_value=value)

    def vector(self, name, rgb):
        return self.node(unreal.MaterialExpressionVectorParameter, -1400, parameter_name=name,
                         default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))

    def const(self, value):
        return self.node(unreal.MaterialExpressionConstant, -1200, r=value)

    def const2(self, a, b):
        return self.node(unreal.MaterialExpressionConstant2Vector, -1200, r=a, g=b)

    def const3(self, rgb):
        return self.node(unreal.MaterialExpressionConstant3Vector, -1200, constant=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))

    def mpc(self, collection, name):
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

    def maxf(self, a, b):
        return self.binary(unreal.MaterialExpressionMax, a, b)

    def unary(self, cls, src, **props):
        expr = self.node(cls, **props)
        self.link(src, expr, "")
        return expr

    def sat(self, a):
        return self.unary(unreal.MaterialExpressionSaturate, a)

    def one_minus(self, a):
        return self.unary(unreal.MaterialExpressionOneMinus, a)

    def sine(self, a):
        return self.unary(unreal.MaterialExpressionSine, a, period=6.283185)

    def frac(self, a):
        return self.unary(unreal.MaterialExpressionFrac, a)

    def floor(self, a):
        return self.unary(unreal.MaterialExpressionFloor, a)

    def absf(self, a):
        return self.unary(unreal.MaterialExpressionAbs, a)

    def normalize(self, a):
        return self.unary(unreal.MaterialExpressionNormalize, a)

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

    def length(self, a, zero):
        """|a| via Distance(a, zero); zero must have a's dimension."""
        expr = self.node(unreal.MaterialExpressionDistance)
        self.link(a, expr, "A")
        self.link(zero, expr, "B")
        return expr

    def noise(self, position, levels=1, out_min=0.0, out_max=1.0):
        expr = self.node(unreal.MaterialExpressionNoise, -900, scale=1.0, quality=1, levels=levels,
                         turbulence=False, output_min=out_min, output_max=out_max, level_scale=2.0)
        try_set(expr, "noise_function", unreal.NoiseFunction.NOISEFUNCTION_GRADIENT_TEX)
        self.link(position, expr, "World Position")  # pin is "World Position" in UE 5.9
        return expr


def set_usage(material, instanced=True, nanite=False):
    try_set(material, "used_with_skeletal_mesh", False)
    try_set(material, "used_with_instanced_static_meshes", instanced)
    if nanite:
        try_set(material, "used_with_nanite", True)


def unlit_translucent(m, two_sided):
    try_set(m, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    try_set(m, "two_sided", two_sided)
    # Thin weather layers must not smear in TAA/TSR history or fog the depth of field.
    pass_enum = getattr(unreal, "MaterialTranslucencyPass", None)
    if pass_enum is not None and hasattr(pass_enum, "MTP_AFTER_DOF"):
        try_set(m, "translucency_pass", pass_enum.MTP_AFTER_DOF)


# --------------------------------------------------------------------------- MPC
def ensure_world_parameters():
    """Adds the weather scalars to MPC_MythWorld. Returns (collection or None, set of scalar names)."""
    mpc = EAL.load_asset(MPC_PATH) if EAL.does_asset_exist(MPC_PATH) else None
    if mpc is None:
        warn("MPC_MythWorld not found (run SetupAssets.py first): materials use their own parameters only")
        return None, set()
    scalars = list(mpc.get_editor_property("scalar_parameters"))
    names = set(str(p.get_editor_property("parameter_name")) for p in scalars)
    added = False
    for name, value in (("Wetness", 0.0), ("RainIntensity", 0.0)):
        if name not in names:
            p = unreal.CollectionScalarParameter()
            p.set_editor_property("parameter_name", name)
            p.set_editor_property("default_value", value)
            scalars.append(p)
            names.add(name)
            added = True
    if added:
        if try_set(mpc, "scalar_parameters", scalars):
            EAL.save_loaded_asset(mpc)
            log("MPC_MythWorld: added Wetness / RainIntensity")
        else:
            names = set(str(p.get_editor_property("parameter_name")) for p in mpc.get_editor_property("scalar_parameters"))
    return mpc, names


# --------------------------------------------------------------------------- water normal
def water_normal_texture():
    path = "%s/%s" % (TEX_ROOT, WATER_NORMAL)
    if EAL.does_asset_exist(path):
        return EAL.load_asset(path)
    candidates = []
    try:
        candidates.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Art", "Textures", WATER_NORMAL + ".png"))
    except NameError:
        pass
    project = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    candidates.append(os.path.join(project, "Art", "Textures", WATER_NORMAL + ".png"))
    source = next((c for c in candidates if os.path.isfile(c)), None)
    if source is None:
        warn("T_WaterNormal_N.png not found (python Tools/gen/water.py): water without normal map")
        return None
    if not EAL.does_directory_exist(TEX_ROOT):
        EAL.make_directory(TEX_ROOT)
    task = unreal.AssetImportTask()
    task.filename = os.path.normpath(source)
    task.destination_path = TEX_ROOT
    task.automated = True
    task.replace_existing = True
    task.save = True
    ASSETS.import_asset_tasks([task])
    tex = EAL.load_asset(path)
    if tex is None:
        warn("could not import " + source)
        return None
    try_set(tex, "compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    try_set(tex, "srgb", False)
    EAL.save_loaded_asset(tex)
    log("imported " + path)
    return tex


# --------------------------------------------------------------------------- materials
def make_rain(world, names):
    """Streak curtains on vertical quads. Pattern lives in (camera-relative) world space,
    so it does not slide with the quads; it falls with Time * Speed."""
    m = new_asset("M_MythRain", unreal.Material, unreal.MaterialFactoryNew())
    unlit_translucent(m, True)
    set_usage(m, instanced=True)
    g = Graph(m)
    wp = g.node(unreal.MaterialExpressionWorldPosition, -1600)
    cam = g.node(unreal.MaterialExpressionCameraPositionWS, -1600)
    op = g.node(unreal.MaterialExpressionObjectPositionWS, -1600)
    time = g.node(unreal.MaterialExpressionTime, -1600)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate, -1600)

    color = g.vector("Color", (0.62, 0.66, 0.72))
    intensity = g.scalar("Intensity", 0.5)
    brightness = g.scalar("Brightness", 1.0)
    speed = g.scalar("Speed", 27.0)
    columns = g.scalar("Columns", 0.5)
    rows = g.scalar("Rows", 0.03)
    threshold = g.scalar("Threshold", 0.6)
    sharp = g.scalar("Sharpness", 6.0)
    haze = g.scalar("Haze", 0.04)
    near_fade = g.scalar("NearFade", 60.0)
    top_fade = g.scalar("TopFade", 100000.0)
    tilt = g.vector("Tilt", (0.0, 0.0, 0.0))

    # World position modulo 20 m around the camera: precise floats anywhere in the world.
    cam_wrap = g.mul(g.frac(g.div(cam, 2000.0)), 2000.0)
    rel = g.add(g.sub(wp, cam), cam_wrap)
    horiz = g.mul(g.mask(rel, r=True, g=True), columns)
    vert = g.add(g.mul(g.mask(rel, b=True), rows), g.mul(time, speed))
    n = g.noise(g.append(horiz, vert), levels=1)
    n2 = g.noise(g.add(g.mul(g.append(horiz, vert), 1.7), 31.0), levels=1)
    streak = g.sat(g.mul(g.sub(g.maxf(n, n2), threshold), sharp))

    # Soft borders on every side of the quad (UV symmetric: orientation does not matter).
    u = g.mask(uv, r=True)
    v = g.mask(uv, g=True)
    edge_u = g.sat(g.mul(g.binary(unreal.MaterialExpressionMin, u, g.one_minus(u)), 6.0))
    edge_v = g.sat(g.mul(g.binary(unreal.MaterialExpressionMin, v, g.one_minus(v)), 6.0))
    edge = g.mul(edge_u, edge_v)
    depth = g.node(unreal.MaterialExpressionPixelDepth, -1600)
    near = g.sat(g.div(g.sub(depth, near_fade), 200.0))
    # Near rings fade out above TopFade (cm over the camera): rain is seen around, not overhead.
    top = g.sat(g.div(g.sub(top_fade, g.mask(g.sub(wp, cam), b=True)), 900.0))
    opacity = g.mul(g.mul(g.mul(g.mul(g.add(streak, haze), intensity), edge), near), top)

    lit = g.mul(color, brightness)
    g.out(lit, MP.MP_EMISSIVE_COLOR)
    g.out(g.sat(opacity), MP.MP_OPACITY)

    # Lean in the wind: vertices above the quad centre move along Tilt.
    local_z = g.mask(g.sub(wp, op), b=True)
    g.out(g.mul(local_z, tilt), MP.MP_WORLD_POSITION_OFFSET)
    return m


def make_mote(world, names):
    """Particles wrapped in a box around the camera (vertex shader only):
    pos = cam + wrap(instance - cam + Offset + Velocity * (Time - TimeStamp) + sway)."""
    m = new_asset("M_MythAmbientMote", unreal.Material, unreal.MaterialFactoryNew())
    unlit_translucent(m, False)
    set_usage(m, instanced=True)
    g = Graph(m)
    wp = g.node(unreal.MaterialExpressionWorldPosition, -1600)
    op = g.node(unreal.MaterialExpressionObjectPositionWS, -1600)
    cam = g.node(unreal.MaterialExpressionCameraPositionWS, -1600)
    time = g.node(unreal.MaterialExpressionTime, -1600)
    rnd = g.node(unreal.MaterialExpressionPerInstanceRandom, -1600)

    color = g.vector("Color", (1.0, 1.0, 1.0))
    opacity_p = g.scalar("Opacity", 0.5)
    emissive_p = g.scalar("Emissive", 1.0)
    brightness = g.scalar("Brightness", 1.0)
    level = g.scalar("Level", 0.0)
    box = g.vector("BoxHalf", (1000.0, 1000.0, 600.0))
    offset = g.vector("Offset", (0.0, 0.0, 0.0))
    velocity = g.vector("Velocity", (0.0, 0.0, 0.0))
    stamp = g.scalar("TimeStamp", 0.0)
    sway = g.scalar("Sway", 0.0)
    glow = g.scalar("Glow", 0.0)
    tilt = g.vector("Tilt", (0.0, 0.0, 0.0))
    near_fade = g.scalar("NearFade", 40.0)
    # Rain readability (0 = off for ash, motes, fireflies): PixelCover is the cm a pixel spans per
    # cm of distance; a streak thinner than that (Thickness, cm) is widened in the vertex shader and
    # its opacity divided by the same factor, so far drops neither vanish nor shimmer.
    pixel_cover = g.scalar("PixelCover", 0.0)
    thickness = g.scalar("Thickness", 1.0)
    soft_edge = g.scalar("SoftEdge", 0.0)
    rim = g.scalar("Rim", 0.0)

    # Camera-relative first (large world coordinates stay precise).
    rel = g.sub(op, cam)
    dt = g.sub(time, stamp)
    phase = g.mul(rnd, 40.0)
    sx = g.sine(g.add(g.mul(time, 0.7), phase))
    sy = g.sine(g.add(g.mul(time, 0.5), g.add(g.mul(rnd, 23.0), 1.5708)))
    sz = g.mul(g.sine(g.add(g.mul(time, 0.9), g.mul(rnd, 11.0))), 0.4)
    sway_v = g.mul(g.append(g.append(sx, sy), sz), sway)
    q = g.add(g.add(g.add(rel, offset), g.mul(velocity, dt)), sway_v)
    period = g.mul(box, 2.0)
    wrapped = g.sub(g.mul(g.frac(g.div(g.add(q, box), period)), period), box)
    move = g.sub(wrapped, rel)

    # Shrink to nothing at the box faces, right at the camera and with Level (fades).
    ratio = g.div(g.absf(wrapped), box)
    edge = g.maxf(g.maxf(g.mask(ratio, r=True), g.mask(ratio, g=True)), g.mask(ratio, b=True))
    edge_fade = g.sat(g.mul(g.one_minus(edge), 4.0))
    dist = g.length(wrapped, g.const3((0.0, 0.0, 0.0)))
    near = g.sat(g.div(g.sub(dist, near_fade), 80.0))
    scale = g.mul(g.mul(level, edge_fade), near)
    local = g.sub(wp, op)
    shrink = g.mul(local, g.sub(scale, 1.0))
    lean = g.mul(g.mul(g.mask(local, b=True), scale), tilt)
    widen_v = g.maxf(g.div(g.mul(dist, pixel_cover), thickness), 1.0)
    local_xy = g.append(g.mask(local, r=True, g=True), g.const(0.0))
    widen = g.mul(g.mul(local_xy, g.sub(widen_v, 1.0)), scale)
    g.out(g.add(g.add(g.add(move, shrink), lean), widen), MP.MP_WORLD_POSITION_OFFSET)

    # Fireflies blink (Glow = 1); everything else glows steadily.
    blink = g.sat(g.sub(g.mul(g.sine(g.add(g.mul(time, 2.1), g.mul(rnd, 37.0))), 2.0), 0.4))
    pulse = g.lerp(1.0, blink, glow)
    # Edge terms from the facing ratio (round drop meshes: soft borders, bright glinting rims).
    ndv_dot = g.node(unreal.MaterialExpressionDotProduct)
    g.link(g.node(unreal.MaterialExpressionVertexNormalWS, -1600), ndv_dot, "A")
    g.link(g.node(unreal.MaterialExpressionCameraVectorWS, -1600), ndv_dot, "B")
    ndv = g.absf(ndv_dot)
    soft = g.lerp(1.0, g.sat(g.mul(ndv, 1.6)), soft_edge)
    rim_term = g.add(g.mul(g.one_minus(ndv), rim), 1.0)
    widen_p = g.maxf(g.div(g.mul(g.node(unreal.MaterialExpressionPixelDepth, -1600), pixel_cover), thickness), 1.0)

    emissive = g.mul(g.mul(g.mul(g.mul(color, emissive_p), brightness), pulse), rim_term)
    g.out(emissive, MP.MP_EMISSIVE_COLOR)
    g.out(g.sat(g.div(g.mul(g.mul(opacity_p, level), soft), widen_p)), MP.MP_OPACITY)
    return m


def make_splash(world, names):
    """Rings on a plane (looping per instance with Loop = 1, or driven by Progress), or a
    fading spout column (Spout = 1)."""
    m = new_asset("M_MythSplash", unreal.Material, unreal.MaterialFactoryNew())
    unlit_translucent(m, True)
    set_usage(m, instanced=True)
    g = Graph(m)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate, -1600)
    time = g.node(unreal.MaterialExpressionTime, -1600)
    rnd = g.node(unreal.MaterialExpressionPerInstanceRandom, -1600)

    color = g.vector("Color", (0.8, 0.85, 0.9))
    intensity = g.scalar("Intensity", 1.0)
    brightness = g.scalar("Brightness", 1.0)
    loop = g.scalar("Loop", 0.0)
    spout = g.scalar("Spout", 0.0)
    progress_p = g.scalar("Progress", 0.0)
    rate = g.scalar("Rate", 1.6)

    loop_t = g.frac(g.add(g.mul(time, rate), g.mul(rnd, 7.0)))
    p = g.lerp(progress_p, loop_t, loop)
    fade = g.one_minus(p)
    d = g.mul(g.length(uv, g.const2(0.5, 0.5)), 2.0)
    ring = g.mul(g.sat(g.one_minus(g.mul(g.absf(g.sub(d, p)), 9.0))), fade)
    ring2 = g.mul(g.mul(g.sat(g.one_minus(g.mul(g.absf(g.sub(d, g.mul(p, 0.55))), 12.0))), fade), 0.6)
    inside = g.sat(g.mul(g.one_minus(d), 6.0))
    impact = g.mul(g.sat(g.one_minus(g.mul(d, 3.0))), g.sat(g.one_minus(g.mul(p, 4.0))))
    rings = g.add(g.mul(g.add(ring, ring2), inside), g.mul(impact, 0.9))
    spout_op = g.mul(fade, 0.55)
    opacity = g.mul(g.lerp(rings, spout_op, spout), intensity)

    light = brightness
    if world is not None and "Night" in names:
        light = g.mul(brightness, g.lerp(1.0, 0.15, g.mpc(world, "Night")))
    g.out(g.mul(color, light), MP.MP_EMISSIVE_COLOR)
    g.out(g.sat(opacity), MP.MP_OPACITY)
    return m


def make_water(world, names, normal_tex):
    """Opaque, glossy water (reflections from Lumen / SSR): two panning normal maps moved
    along Flow, rain ripple rings per 32 cm cell, colour from depth and Fresnel."""
    m = new_asset("M_MythWater", unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    set_usage(m, instanced=False, nanite=True)
    g = Graph(m)
    wp = g.node(unreal.MaterialExpressionWorldPosition, -1600)
    time = g.node(unreal.MaterialExpressionTime, -1600)

    shallow = g.vector("ShallowColor", (0.10, 0.22, 0.22))
    deep = g.vector("DeepColor", (0.01, 0.04, 0.05))
    extra_depth = g.scalar("ExtraDepth", 60.0)
    flow = g.vector("Flow", (0.0, 0.0, 0.0))
    rain_p = g.scalar("RainIntensity", 0.0)
    wave = g.scalar("WaveStrength", 0.45)
    roughness = g.scalar("Roughness", 0.04)

    rain = rain_p
    if world is not None and "RainIntensity" in names:
        rain = g.maxf(rain_p, g.mpc(world, "RainIntensity"))
    if world is not None and "WindStrength" in names:
        wave = g.mul(wave, g.add(g.mpc(world, "WindStrength"), 0.6))

    xy = g.mask(wp, r=True, g=True)
    flow_xy = g.mul(g.mask(flow, r=True, g=True), time)
    moved = g.sub(xy, flow_xy)
    nxy = None
    if normal_tex is not None:
        uv1 = g.add(g.div(moved, 350.0), g.mul(g.const2(0.012, 0.007), time))
        uv2 = g.add(g.div(g.mul(moved, 1.15), 130.0), g.mul(g.const2(-0.009, 0.013), time))
        samples = []
        for uv_in in (uv1, uv2):
            s = g.node(unreal.MaterialExpressionTextureSample, -1100, texture=normal_tex,
                       sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
            g.link(uv_in, s, "UVs")
            samples.append(g.mask(s, r=True, g=True))
        nxy = g.mul(g.add(samples[0], samples[1]), wave)
    else:
        # No texture: soft procedural swell from noise (cheaper detail, still alive).
        p3 = g.append(g.div(moved, 90.0), g.mul(time, 0.25))
        a = g.noise(p3, levels=2, out_min=-1.0, out_max=1.0)
        b = g.noise(g.add(p3, 17.0), levels=2, out_min=-1.0, out_max=1.0)
        nxy = g.mul(g.append(a, b), g.mul(wave, 0.5))

    # Rain ripples: one expanding ring per 32 cm cell, random phase; more cells with more rain.
    cell = g.div(xy, 32.0)
    local = g.sub(g.frac(cell), 0.5)
    cell_id = g.floor(cell)
    r = g.noise(g.append(g.add(g.mul(cell_id, 0.37), 0.11), g.const(0.5)), levels=1)
    phase = g.frac(g.add(g.mul(time, 1.1), g.mul(r, 5.0)))
    d = g.length(local, g.const2(0.0, 0.0))
    ring = g.mul(g.sat(g.one_minus(g.mul(g.absf(g.sub(d, g.mul(phase, 0.45))), 16.0))), g.one_minus(phase))
    active = g.sat(g.mul(g.sub(g.mul(rain, 1.1), r), 5.0))
    direction = g.div(local, g.add(d, 0.02))
    ripple = g.mul(g.mul(direction, g.mul(ring, active)), 0.9)
    normal = g.normalize(g.append(g.add(nxy, ripple), g.const(1.0)))
    g.out(normal, MP.MP_NORMAL)

    fresnel = g.node(unreal.MaterialExpressionFresnel, -900, exponent=5.0, base_reflect_fraction=0.04)
    depth = g.sat(g.div(extra_depth, 250.0))
    base = g.lerp(shallow, deep, g.sat(g.add(g.mul(depth, 0.7), g.mul(fresnel, 0.5))))
    g.out(base, MP.MP_BASE_COLOR)
    g.out(g.add(roughness, g.mul(rain, 0.05)), MP.MP_ROUGHNESS)
    g.out(g.const(0.0), MP.MP_METALLIC)
    g.out(g.const(0.6), MP.MP_SPECULAR)
    return m


def main():
    if not EAL.does_directory_exist(ROOT):
        EAL.make_directory(ROOT)
    world, names = ensure_world_parameters()
    normal_tex = water_normal_texture()
    built = [make_rain(world, names), make_mote(world, names), make_splash(world, names),
             make_water(world, names, normal_tex)]
    for material in built:
        MEL.layout_material_expressions(material)
        MEL.recompile_material(material)
        EAL.save_loaded_asset(material)
        log("built " + material.get_path_name())
    log("done: %d weather/water materials" % len(built))


main()
