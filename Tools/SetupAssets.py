"""
Пепел Олимпа / MythFPS: creates the procedural master materials and the world
parameter collection the C++ code looks for (see UMythAssetSettings).

Run once from the project folder (idempotent: existing assets are rebuilt):
  UnrealEditor-Cmd.exe MythFPS.uproject -run=pythonscript -script="<abs path>/Tools/SetupAssets.py" -unattended -nop4 -nosplash -AllowCommandletRendering
or in the editor: Tools > Execute Python Script.

Everything is generated from math nodes and engine noise: no imported textures,
so the look is original and the project stays free of third-party assets.
"""
import unreal

ROOT = "/Game/Myth/Materials"
MEL = unreal.MaterialEditingLibrary
ASSETS = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary

MP = unreal.MaterialProperty


def log(msg):
    unreal.log("[MythSetup] " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as exc:  # property names differ slightly between engine versions
        unreal.log_warning("[MythSetup] cannot set %s.%s: %s" % (obj.get_class().get_name(), prop, exc))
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
    """Tiny helper that lays nodes out in columns and wires them by name."""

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
            unreal.log_warning("[MythSetup] link failed %s -> %s.%s" % (src.get_class().get_name(), dst.get_class().get_name(), dst_input))

    def out(self, src, prop, src_output=""):
        if not MEL.connect_material_property(src, src_output, prop):
            unreal.log_warning("[MythSetup] output failed -> %s" % prop)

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

    def vs_position(self):
        """Pre-skinned local position passed to the pixel shader (the node itself is vertex-shader only)."""
        pre_skinned = self.node(unreal.MaterialExpressionPreSkinnedPosition, -1600)
        interp = self.node(unreal.MaterialExpressionVertexInterpolator, -1400)
        self.link(pre_skinned, interp, "VS")
        return interp

    def noise(self, position, levels=4, turbulence=False, out_min=0.0, out_max=1.0, function=None):
        expr = self.node(unreal.MaterialExpressionNoise, -900, scale=1.0, quality=1, levels=levels,
                         turbulence=turbulence, output_min=out_min, output_max=out_max, level_scale=2.0)
        if function is not None:
            try_set(expr, "noise_function", function)
        else:
            try_set(expr, "noise_function", unreal.NoiseFunction.NOISEFUNCTION_GRADIENT_TEX)
        self.link(position, expr, "World Position")  # pin is "World Position" in UE 5.9
        return expr


def set_usage(material, skeletal=False, instanced=True):
    try_set(material, "used_with_skeletal_mesh", skeletal)
    try_set(material, "used_with_instanced_static_meshes", instanced)
    # Nanite is on (SM6): without this flag a cooked build draws Nanite meshes with the default material.
    try_set(material, "used_with_nanite", True)


def build_surface_layers(g, position, world_params, creature=False):
    """Shared stone/metal/flesh look. Returns (base_color, roughness, metallic, emissive, normal, n_fine)."""
    color = g.vector("Color", (0.78, 0.75, 0.68))
    color2 = g.vector("Color2", (0.6, 0.57, 0.5))
    vein_color = g.vector("VeinColor", (0.12, 0.11, 0.1))
    emissive_color = g.vector("EmissiveColor", (0.0, 0.0, 0.0))
    vein_amount = g.scalar("VeinAmount", 0.3)
    metallic = g.scalar("Metallic", 0.0)
    roughness = g.scalar("Roughness", 0.7)
    emissive_strength = g.scalar("EmissiveStrength", 0.0)
    noise_scale = g.scalar("NoiseScale", 0.01)
    pulse_speed = g.scalar("PulseSpeed", 0.0)
    bumpiness = g.scalar("Bumpiness", 0.35)

    p = g.mul(position, noise_scale)
    n_large = g.noise(p, levels=4)
    n_vein = g.noise(g.mul(p, 3.7), levels=3, turbulence=True)
    n_fine = g.noise(g.mul(p, 14.0), levels=2)
    n_fine2 = g.noise(g.add(g.mul(p, 13.0), 17.3), levels=2)

    # Patches of the second color (patina, darker stone, mottled skin).
    patch = g.sat(g.mul(g.sub(n_large, 0.38), 2.4))
    base = g.lerp(color, color2, patch)
    base = g.mul(base, g.add(g.mul(n_fine, 0.3), 0.85))

    # Veins: thin ridges of turbulent noise (marble veins, basalt cracks, ichor in flesh).
    vein = g.sat(g.one_minus(g.mul(n_vein, 12.0)))
    vein_mask = g.mul(vein, vein_amount)
    base = g.lerp(base, vein_color, vein_mask)

    rough = g.mul(roughness, g.add(g.mul(n_fine, 0.4), 0.8))
    metal = metallic

    if not creature and world_params is not None:
        # Ash storms leave grey ash on every upward-facing surface.
        storm = g.mpc(world_params, "Storm")
        normal_ws = g.node(unreal.MaterialExpressionVertexNormalWS)
        up = g.sat(g.mul(g.sub(g.mask(normal_ws, b=True), 0.55), 5.0))
        ash = g.mul(g.mul(up, storm), g.sat(g.mul(n_fine2, 1.6)))
        base = g.lerp(base, g.const3((0.33, 0.32, 0.30)), ash)
        rough = g.lerp(rough, 1.0, ash)
        metal = g.mul(metallic, g.one_minus(ash))
        # Rain soaks everything (tops most): darker and glossier while Wetness (MPC) is up.
        wet = g.mul(g.mpc(world_params, "Wetness"), g.add(g.mul(g.sat(g.mask(normal_ws, b=True)), 0.5), 0.5))
        base = g.mul(base, g.lerp(1.0, 0.6, wet))
        rough = g.lerp(rough, 0.12, wet)

    time = g.node(unreal.MaterialExpressionTime)
    pulse = g.add(g.mul(g.sine(g.mul(time, pulse_speed)), 0.35), 0.65)
    emissive = g.mul(g.mul(g.mul(emissive_color, emissive_strength), vein_mask), pulse)

    # Surface breakup in the normal: pits and chisel marks from two fine noises.
    nx = g.mul(g.sub(n_fine, 0.5), bumpiness)
    ny = g.mul(g.sub(n_fine2, 0.5), bumpiness)
    normal = g.append(g.append(nx, ny), g.const(1.0))
    return base, rough, metal, emissive, normal


def make_surface(world_params):
    m = new_asset("M_MythSurface", unreal.Material, unreal.MaterialFactoryNew())
    set_usage(m, skeletal=False, instanced=True)
    g = Graph(m)
    position = g.node(unreal.MaterialExpressionWorldPosition, -1400)
    base, rough, metal, emissive, normal = build_surface_layers(g, position, world_params)
    g.out(base, MP.MP_BASE_COLOR)
    g.out(rough, MP.MP_ROUGHNESS)
    g.out(metal, MP.MP_METALLIC)
    g.out(emissive, MP.MP_EMISSIVE_COLOR)
    g.out(normal, MP.MP_NORMAL)
    return m


def make_creature(world_params):
    m = new_asset("M_MythCreature", unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_MASKED)
    try_set(m, "opacity_mask_clip_value", 0.5)
    set_usage(m, skeletal=True, instanced=False)
    g = Graph(m)
    # Pre-skinned local position: the pattern sticks to the body while it animates.
    position = g.vs_position()
    base, rough, metal, emissive, normal = build_surface_layers(g, position, world_params, creature=True)

    rim_color = g.vector("RimColor", (0.0, 0.0, 0.0))
    fresnel = g.node(unreal.MaterialExpressionFresnel, exponent=3.0, base_reflect_fraction=0.0)
    emissive = g.add(emissive, g.mul(g.mul(rim_color, fresnel), 0.8))

    # Dissolve into ash with a glowing ember edge.
    dissolve = g.scalar("Dissolve", 0.0)
    edge_color = g.vector("DissolveEdgeColor", (1.0, 0.35, 0.05))
    n_dissolve = g.noise(g.mul(position, 0.06), levels=3)
    mask_value = g.sub(g.add(n_dissolve, 0.5), g.mul(dissolve, 1.05))
    edge = g.mul(g.sat(g.one_minus(g.mul(g.sub(mask_value, 0.5), 16.0))), g.sat(g.mul(dissolve, 50.0)))
    emissive = g.add(emissive, g.mul(g.mul(edge_color, edge), 25.0))

    g.out(base, MP.MP_BASE_COLOR)
    g.out(rough, MP.MP_ROUGHNESS)
    g.out(metal, MP.MP_METALLIC)
    g.out(emissive, MP.MP_EMISSIVE_COLOR)
    g.out(normal, MP.MP_NORMAL)
    g.out(mask_value, MP.MP_OPACITY_MASK)
    return m


def make_glow():
    m = new_asset("M_MythGlow", unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    set_usage(m, skeletal=True, instanced=True)
    g = Graph(m)
    color = g.vector("Color", (0.1, 0.95, 0.8))
    strength = g.scalar("EmissiveStrength", 1.0)
    g.out(g.mul(color, strength), MP.MP_EMISSIVE_COLOR)
    return m


def make_foliage(world_params):
    m = new_asset("M_MythFoliage", unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "two_sided", True)
    set_usage(m, skeletal=False, instanced=True)
    g = Graph(m)
    color = g.vector("Color", (0.42, 0.36, 0.16))
    burn_vs = g.node(unreal.MaterialExpressionPerInstanceCustomData, -1600, data_index=0)
    burn = g.node(unreal.MaterialExpressionVertexInterpolator, -1400)  # custom data is vertex-shader only
    g.link(burn_vs, burn, "VS")
    local = g.vs_position()
    world = g.node(unreal.MaterialExpressionWorldPosition, -1400)
    # The vertex-shader path (world position offset) cannot read interpolator outputs,
    # so it uses the raw vertex-only nodes directly.
    local_vs = g.node(unreal.MaterialExpressionPreSkinnedPosition, -1600)
    height_vs = g.sat(g.add(g.mul(g.mask(local_vs, b=True), 0.01), 0.5))

    # Color: dry stalks with variation, charred black as they burn, glowing embers mid-burn.
    n = g.noise(g.mul(world, 0.004), levels=2)
    dry = g.lerp(color, g.mul(color, 1.35), n)
    height = g.sat(g.add(g.mul(g.mask(local, b=True), 0.01), 0.5))
    dry = g.mul(dry, g.add(g.mul(height, 0.6), 0.55))  # darker at the roots
    base = g.lerp(dry, g.const3((0.02, 0.018, 0.016)), g.sat(g.mul(burn, 1.6)))
    ember = g.sat(g.sub(1.0, g.mul(g.mul(g.sub(burn, 0.45), g.sub(burn, 0.45)), 22.0)))
    emissive = g.mul(g.const3((1.0, 0.32, 0.05)), g.mul(g.mul(ember, height), 18.0))

    # Wind: tips sway along the world wind, with gusts rolling across the field.
    strength = g.mpc(world_params, "WindStrength")
    direction = g.mpc(world_params, "WindDirection")
    time = g.node(unreal.MaterialExpressionTime)
    phase = g.add(g.mul(time, 2.2), g.mul(g.add(g.mask(world, r=True), g.mask(world, g=True)), 0.004))
    gust = g.add(g.mul(g.sine(phase), 0.45), 0.75)
    flutter = g.mul(g.sine(g.add(g.mul(time, 7.0), g.mul(g.mask(world, r=True), 0.05))), 0.15)
    sway = g.mul(g.mul(g.mul(height_vs, height_vs), g.add(gust, flutter)), g.mul(strength, 38.0))
    sway = g.mul(sway, g.one_minus(burn_vs))
    wpo = g.append(g.mul(g.mask(direction, r=True, g=True), sway), g.const(0.0))

    g.out(base, MP.MP_BASE_COLOR)
    g.out(g.const(0.85), MP.MP_ROUGHNESS)
    g.out(emissive, MP.MP_EMISSIVE_COLOR)
    g.out(wpo, MP.MP_WORLD_POSITION_OFFSET)
    return m


def make_world_parameters():
    mpc = new_asset("MPC_MythWorld", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    scalars = []
    for name, value in (("WindStrength", 0.35), ("Storm", 0.0), ("TimeOfDay", 17.2), ("Night", 0.0),
                        # Weather: written by the weather system, read by M_MythPBR (Tools/SetupArt.py).

                        ("Wetness", 0.0), ("RainIntensity", 0.0)):
        p = unreal.CollectionScalarParameter()
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", value)
        scalars.append(p)
    mpc.set_editor_property("scalar_parameters", scalars)
    v = unreal.CollectionVectorParameter()
    v.set_editor_property("parameter_name", "WindDirection")
    v.set_editor_property("default_value", unreal.LinearColor(0.9, 0.3, 0.0, 0.0))
    mpc.set_editor_property("vector_parameters", [v])
    EAL.save_loaded_asset(mpc)
    return mpc


def make_flame(name, smoke):
    """Volumetric-looking flame (or smoke) for crossed vertical quads: the shape comes from
    the quad's own bounds (bottom = base, top = tip) and rising 3D noise, so it needs no UVs
    or textures and works for any size."""
    m = new_asset(name, unreal.Material, unreal.MaterialFactoryNew())
    try_set(m, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    try_set(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT if smoke else unreal.BlendMode.BLEND_ADDITIVE)
    try_set(m, "two_sided", True)
    set_usage(m, skeletal=False, instanced=True)
    g = Graph(m)
    wp = g.node(unreal.MaterialExpressionWorldPosition, -1600)
    op = g.node(unreal.MaterialExpressionObjectPositionWS, -1600)
    bounds = g.node(unreal.MaterialExpressionObjectBounds, -1600)
    time = g.node(unreal.MaterialExpressionTime, -1600)
    seed = g.scalar("Seed", 0.0)
    rise = g.scalar("RiseSpeed", 60.0 if smoke else 140.0)

    # Height along the quad (0 at the base, 1 at the tip) and distance from its axis (0..1).
    dz = g.sub(g.mask(wp, b=True), g.mask(op, b=True))
    height = g.mask(bounds, b=True)
    h = g.sat(g.add(g.binary(unreal.MaterialExpressionDivide, dz, height), 0.5))
    half_w = g.mul(g.binary(unreal.MaterialExpressionMax, g.mask(bounds, r=True), g.mask(bounds, g=True)), 0.5)
    dist = g.node(unreal.MaterialExpressionDistance)
    g.link(g.mask(wp, r=True, g=True), dist, "A")
    g.link(g.mask(op, r=True, g=True), dist, "B")
    rad = g.binary(unreal.MaterialExpressionDivide, dist, half_w)

    # Noise that rises with time (world space, so neighbouring flames differ).
    scroll = g.mul(g.const3((0.0, 0.0, 1.0)), g.mul(time, rise))
    npos = g.add(g.sub(wp, scroll), g.mul(g.const3((13.1, 7.7, 3.3)), seed))
    n = g.noise(g.mul(npos, 0.012 if smoke else 0.02), levels=4)
    n2 = g.noise(g.mul(npos, 0.05), levels=3)

    taper = g.one_minus(h)
    if smoke:
        body = g.sub(g.add(g.mul(n, 0.9), g.mul(taper, 0.4)), g.add(g.mul(rad, 0.8), 0.35))
        shape = g.sat(g.mul(body, 2.0))
        fade = g.mul(g.sat(g.mul(h, 3.0)), g.sat(g.mul(taper, 2.5)))
        opacity = g.mul(g.mul(shape, fade), g.scalar("Opacity", 0.45))
        color = g.mul(g.vector("Color", (0.06, 0.055, 0.05)), g.add(g.mul(n2, 0.5), 0.75))
        g.out(color, MP.MP_EMISSIVE_COLOR)
        g.out(opacity, MP.MP_OPACITY)
    else:
        body = g.sub(g.add(g.mul(taper, 1.15), g.sub(g.mul(n, 0.7), 0.35)), rad)
        shape = g.sat(g.mul(body, 3.0))
        base_fade = g.sat(g.mul(h, 10.0))
        flame = g.mul(g.mul(shape, base_fade), g.add(g.mul(n2, 0.5), 0.5))
        # Squared falloff: soft dark-red edges, bright only in the dense core (no white wall when layered).
        flame = g.mul(flame, flame)
        core = g.sat(g.mul(g.sub(flame, 0.55), 3.0))
        tint = g.lerp(g.vector("Color", (0.9, 0.22, 0.03)), g.const3((1.0, 0.6, 0.22)), core)
        g.out(g.mul(g.mul(tint, flame), g.scalar("Intensity", 12.0)), MP.MP_EMISSIVE_COLOR)
    return m


def main():
    if not EAL.does_directory_exist(ROOT):
        EAL.make_directory(ROOT)
    world = make_world_parameters()
    built = [make_surface(world), make_creature(world), make_glow(), make_foliage(world),
             make_flame("M_MythFire", False), make_flame("M_MythSmoke", True)]
    for material in built:
        MEL.layout_material_expressions(material)
        MEL.recompile_material(material)
        EAL.save_loaded_asset(material)
        log("built " + material.get_path_name())
    log("done: %d materials + MPC_MythWorld" % len(built))


main()
