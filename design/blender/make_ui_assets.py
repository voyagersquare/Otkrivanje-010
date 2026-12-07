# Otkrivanje - grafika sučelja renderirana u Blenderu (Cycles).
#
# Pokretanje (iz korijena repozitorija):
#   blender -b --factory-startup -P design/blender/make_ui_assets.py -- plugin/Resources/ui
# Samo logo i ikona:
#   blender -b --factory-startup -P design/blender/make_ui_assets.py -- plugin/Resources/ui 160 logo
#
# Renderira (u dvostrukoj rezoluciji, za oštar prikaz na HiDPI zaslonima):
#   display_bg.png        stakleni tamnoplavi zaslon u metalnom okviru (9-slice)
#   toolbar_bg.png        brušeni metal za gornju traku
#   bottombar_bg.png      brušeni metal za donju traku
#   btn_play_off/on.png   3D gumb PLAY
#   btn_stop_off/on.png   3D gumb STOP
#   btn_off/on.png        prazan 3D gumb (tekst crta sučelje)
#   logo.png              logo (disk sa svjetlećim stupcima)
#   app_icon.png          isti logo 512x512 za ikonu programa (exe, prečac na radnoj površini)
#
# Za promjenu izgleda dovoljno je mijenjati boje i dimenzije u ovoj skripti i ponovno je pokrenuti.

import math
import os
import sys

import bpy

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT_DIR = os.path.abspath(ARGS[0] if ARGS else "plugin/Resources/ui")
SAMPLES = int(ARGS[1]) if len(ARGS) > 1 else 160
os.makedirs(OUT_DIR, exist_ok=True)

# Boje (linearni RGB)
NAVY_TOP = (0.020, 0.065, 0.150)
NAVY_BOTTOM = (0.004, 0.016, 0.045)
FRAME = (0.030, 0.034, 0.042)
METAL = (0.060, 0.064, 0.072)
BODY = (0.018, 0.022, 0.030)
PLAY_GLOW = (0.06, 0.85, 0.40)
STOP_GLOW = (0.95, 0.16, 0.05)
ACCENT = (0.20, 0.75, 1.00)


# ---------------------------------------------------------------------------
# pomoćne funkcije

def new_scene(width, height, transparent=False, samples=SAMPLES, ortho_scale=None):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.cycles.use_denoising = False
    sc.cycles.use_adaptive_sampling = True
    sc.cycles.adaptive_threshold = 0.005
    sc.render.resolution_x = width
    sc.render.resolution_y = height
    sc.render.resolution_percentage = 100
    sc.render.film_transparent = transparent
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.render.image_settings.compression = 90
    sc.view_settings.view_transform = "Standard"
    sc.view_settings.look = "None"

    world = bpy.data.worlds.new("World")
    sc.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (0.03, 0.035, 0.045, 1.0)
    bg.inputs[1].default_value = 0.25

    cam_data = bpy.data.cameras.new("Camera")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = ortho_scale or max(width, height) / 100.0  # zadano: 1 jedinica = 100 px
    cam = bpy.data.objects.new("Camera", cam_data)
    sc.collection.objects.link(cam)
    cam.location = (0.0, 0.0, 20.0)
    sc.camera = cam
    return sc


def principled(name, color, rough=0.5, metal=0.0, emission=None, strength=0.0, coat=0.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if emission is not None:
        bsdf.inputs["Emission Color"].default_value = (*emission, 1.0)
        bsdf.inputs["Emission Strength"].default_value = strength
    if coat > 0.0:
        bsdf.inputs["Coat Weight"].default_value = coat
        bsdf.inputs["Coat Roughness"].default_value = 0.08
    return mat, bsdf


def rounded_box(name, sx, sy, sz, bevel, location=(0, 0, 0), segments=10, material=None):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=location)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = (sx, sy, sz)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    mod = obj.modifiers.new("Bevel", "BEVEL")
    mod.width = bevel
    mod.segments = segments
    mod.limit_method = "NONE"
    if material is not None:
        obj.data.materials.append(material)
    bpy.ops.object.shade_smooth()
    return obj


def area_light(name, location, size_x, size_y, energy, rotation=(0, 0, 0), color=(1, 1, 1)):
    data = bpy.data.lights.new(name, "AREA")
    data.shape = "RECTANGLE"
    data.size = size_x
    data.size_y = size_y
    data.energy = energy
    data.color = color
    obj = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = location
    obj.rotation_euler = rotation
    return obj


def brushed_metal(name, base, rough=0.38, metal=0.85):
    mat, bsdf = principled(name, base, rough, metal)
    nt = mat.node_tree
    coord = nt.nodes.new("ShaderNodeTexCoord")
    mapping = nt.nodes.new("ShaderNodeMapping")
    mapping.inputs["Scale"].default_value = (1.5, 260.0, 1.0)  # razvučeno po X = brušene linije
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 4.0
    noise.inputs["Detail"].default_value = 8.0
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (*[c * 0.75 for c in base], 1)
    ramp.color_ramp.elements[1].color = (*[c * 1.35 for c in base], 1)
    rough_ramp = nt.nodes.new("ShaderNodeMapRange")
    rough_ramp.inputs["To Min"].default_value = rough - 0.08
    rough_ramp.inputs["To Max"].default_value = rough + 0.08
    nt.links.new(coord.outputs["Object"], mapping.inputs["Vector"])
    nt.links.new(mapping.outputs["Vector"], noise.inputs["Vector"])
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(noise.outputs["Fac"], rough_ramp.inputs["Value"])
    nt.links.new(rough_ramp.outputs["Result"], bsdf.inputs["Roughness"])
    bsdf.inputs["Anisotropic"].default_value = 0.7
    return mat


def add_glow_compositor(size=7, threshold=0.9):
    """Sjaj (fog glow) i za prozirne slike: alfa sjaja se dodaje alfi objekta."""
    sc = bpy.context.scene
    sc.use_nodes = True
    nt = sc.node_tree
    for n in list(nt.nodes):
        nt.nodes.remove(n)
    rl = nt.nodes.new("CompositorNodeRLayers")
    glare = nt.nodes.new("CompositorNodeGlare")
    glare.glare_type = "FOG_GLOW"
    glare.quality = "HIGH"
    glare.size = size
    glare.threshold = threshold
    diff = nt.nodes.new("CompositorNodeMixRGB")
    diff.blend_type = "SUBTRACT"
    bw = nt.nodes.new("CompositorNodeRGBToBW")
    add = nt.nodes.new("CompositorNodeMath")
    add.operation = "ADD"
    add.use_clamp = True
    set_alpha = nt.nodes.new("CompositorNodeSetAlpha")
    set_alpha.mode = "REPLACE_ALPHA"
    comp = nt.nodes.new("CompositorNodeComposite")
    comp.use_alpha = True

    nt.links.new(rl.outputs["Image"], glare.inputs["Image"])
    nt.links.new(glare.outputs["Image"], diff.inputs[1])
    nt.links.new(rl.outputs["Image"], diff.inputs[2])
    nt.links.new(diff.outputs["Image"], bw.inputs["Image"])
    nt.links.new(bw.outputs["Val"], add.inputs[0])
    nt.links.new(rl.outputs["Alpha"], add.inputs[1])
    nt.links.new(glare.outputs["Image"], set_alpha.inputs["Image"])
    nt.links.new(add.outputs["Value"], set_alpha.inputs["Alpha"])
    nt.links.new(set_alpha.outputs["Image"], comp.inputs["Image"])


def render(filename):
    sc = bpy.context.scene
    sc.render.filepath = os.path.join(OUT_DIR, filename)
    bpy.ops.render.render(write_still=True)
    print("[otkrivanje] spremljeno:", sc.render.filepath)


def mesh_from_polygon(name, points, depth, location, material):
    """Ravni lik (npr. trokut) istisnut u visinu depth."""
    mesh = bpy.data.meshes.new(name)
    n = len(points)
    verts = [(x, y, 0.0) for x, y in points] + [(x, y, depth) for x, y in points]
    faces = [list(range(n - 1, -1, -1)), list(range(n, 2 * n))]
    for i in range(n):
        j = (i + 1) % n
        faces.append([i, j, n + j, n + i])
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = location
    obj.data.materials.append(material)
    return obj


# ---------------------------------------------------------------------------
# 1. zaslon

def render_display():
    W, H = 1600, 800
    new_scene(W, H)
    w, h = W / 100.0, H / 100.0

    frame_mat, _ = principled("Frame", FRAME, rough=0.32, metal=0.75)
    frame = rounded_box("Frame", w + 0.02, h + 0.02, 0.6, 0.05, location=(0, 0, -0.3), material=frame_mat)

    # udubljenje za zaslon
    cutter = rounded_box("Cutter", w - 0.62, h - 0.62, 1.0, 0.18, location=(0, 0, 0.0))
    boolean = frame.modifiers.new("Hole", "BOOLEAN")
    boolean.operation = "DIFFERENCE"
    boolean.object = cutter
    frame.modifiers.move(1, 0)  # boolean prije bevela
    cutter.hide_render = True
    cutter.hide_viewport = True

    # staklo zaslona: gradijent + vinjeta, emisija da izgleda kao osvijetljen zaslon
    screen_mat, bsdf = principled("Screen", (0.0, 0.0, 0.0), rough=0.18, coat=1.0)
    nt = screen_mat.node_tree
    coord = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (*NAVY_BOTTOM, 1)
    ramp.color_ramp.elements[1].color = (*NAVY_TOP, 1)
    ramp.color_ramp.elements[1].position = 0.95
    vmap = nt.nodes.new("ShaderNodeMapping")
    vmap.inputs["Location"].default_value = (-0.5, -0.5, 0.0)
    vmap.inputs["Scale"].default_value = (1.0, 1.6, 1.0)
    grad = nt.nodes.new("ShaderNodeTexGradient")
    grad.gradient_type = "SPHERICAL"
    vig = nt.nodes.new("ShaderNodeMapRange")
    vig.inputs["From Min"].default_value = 0.0
    vig.inputs["From Max"].default_value = 1.0
    vig.inputs["To Min"].default_value = 0.55
    vig.inputs["To Max"].default_value = 1.15
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.blend_type = "MULTIPLY"
    mix.inputs["Factor"].default_value = 1.0
    nt.links.new(coord.outputs["Generated"], sep.inputs["Vector"])
    nt.links.new(sep.outputs["Y"], ramp.inputs["Fac"])
    nt.links.new(coord.outputs["Generated"], vmap.inputs["Vector"])
    nt.links.new(vmap.outputs["Vector"], grad.inputs["Vector"])
    nt.links.new(grad.outputs["Fac"], vig.inputs["Value"])
    nt.links.new(ramp.outputs["Color"], mix.inputs[6])
    nt.links.new(vig.outputs["Result"], mix.inputs[7])
    nt.links.new(mix.outputs[2], bsdf.inputs["Emission Color"])
    bsdf.inputs["Emission Strength"].default_value = 1.0

    rounded_box("Screen", w - 0.62, h - 0.62, 0.2, 0.02, location=(0, 0, -0.16), material=screen_mat)

    # svjetla: mekani odsjaj pri vrhu stakla i rubno svjetlo na okviru
    area_light("Top", (0, h * 0.9, 6.0), w * 1.6, 2.0, 900, rotation=(math.radians(-28), 0, 0))
    area_light("Fill", (0, -h, 8.0), w, 2.0, 120, rotation=(math.radians(35), 0, 0))
    area_light("Left", (-w, 0, 3.0), 1.0, h, 120, rotation=(0, math.radians(-60), 0), color=(0.7, 0.85, 1.0))
    render("display_bg.png")


# ---------------------------------------------------------------------------
# 2. trake (gornja i donja)

def render_bar(filename, base, top_highlight=True):
    W, H = 1600, 96
    new_scene(W, H)
    w, h = W / 100.0, H / 100.0
    mat = brushed_metal("Brushed", base)
    # ploča veća od kadra: rubove (linije razdvajanja) crta sučelje
    rounded_box("Bar", w + 1.0, h + 1.0, 0.4, 0.02, location=(0, 0, -0.2), material=mat)
    area_light("Key", (0, h * (2.0 if top_highlight else -2.0), 3.0), w * 3.0, 2.0, 500,
               rotation=(math.radians(-50 if top_highlight else 50), 0, 0))
    area_light("Soft", (0, 0, 10.0), w * 3.0, 12.0, 300)
    render(filename)


# ---------------------------------------------------------------------------
# 3. gumbi

def render_button(filename, icon=None, glow=None):
    W, H = 280, 112
    new_scene(W, H, transparent=True)
    w, h = W / 100.0, H / 100.0

    body_col = BODY if glow is None else tuple(c * 1.6 for c in BODY)
    body_mat, _ = principled("Body", body_col, rough=0.28, metal=0.2, coat=1.0)
    rounded_box("Body", w - 0.16, h - 0.16, 0.36, 0.2, location=(0, 0, 0), material=body_mat)

    # tanki metalni rub
    rim_mat, _ = principled("Rim", (0.16, 0.17, 0.19), rough=0.25, metal=1.0)
    rounded_box("Rim", w - 0.1, h - 0.1, 0.2, 0.2, location=(0, 0, -0.06), material=rim_mat)

    if glow is not None:
        icon_mat, _ = principled("Icon", glow, rough=0.4, emission=glow, strength=2.2)
    else:
        icon_mat, _ = principled("Icon", (0.65, 0.68, 0.72), rough=0.35, emission=(0.8, 0.82, 0.86), strength=0.35)

    z = 0.181
    if icon == "play":
        s = 0.27
        mesh_from_polygon("Play", [(-s * 0.8, -s), (-s * 0.8, s), (s * 1.0, 0.0)], 0.02, (0.04, 0, z), icon_mat)
    elif icon == "stop":
        s = 0.22
        rounded_box("Stop", 2 * s, 2 * s, 0.03, 0.03, location=(0, 0, z), material=icon_mat)
    elif glow is not None:
        # prazan gumb u aktivnom stanju: svjetleća LED crta na dnu
        rounded_box("Led", w * 0.42, 0.05, 0.03, 0.02, location=(0, -h * 0.30, z), material=icon_mat)

    area_light("Key", (0, h * 1.5, 5.0), w * 1.5, 1.0, 140, rotation=(math.radians(-30), 0, 0))
    area_light("Top", (0, 0, 9.0), w * 6.0, h * 6.0, 120)
    if glow is not None:
        add_glow_compositor(size=7, threshold=0.8)
    render(filename)


# ---------------------------------------------------------------------------
# 4. logo

def render_logo(filename="logo.png", size=160, glow_size=6):
    """Okrugli logo; isti model se renderira i u velikoj rezoluciji za ikonu programa."""
    W = H = size
    new_scene(W, H, transparent=True, ortho_scale=1.6)
    disc_mat, _ = principled("Disc", (0.05, 0.055, 0.065), rough=0.25, metal=0.9)
    bpy.ops.mesh.primitive_cylinder_add(vertices=96, radius=0.72, depth=0.3, location=(0, 0, 0))
    disc = bpy.context.active_object
    disc.data.materials.append(disc_mat)
    mod = disc.modifiers.new("Bevel", "BEVEL")
    mod.width = 0.06
    mod.segments = 8
    bpy.ops.object.shade_smooth()

    ring_mat, _ = principled("Ring", ACCENT, emission=ACCENT, strength=4.0)
    bpy.ops.mesh.primitive_torus_add(major_radius=0.6, minor_radius=0.025, location=(0, 0, 0.16))
    bpy.context.active_object.data.materials.append(ring_mat)

    bar_mat, _ = principled("Bars", (0.3, 0.95, 0.85), emission=(0.3, 0.95, 0.85), strength=3.5)
    heights = [0.22, 0.42, 0.62, 0.36, 0.18]
    for i, hgt in enumerate(heights):
        x = (i - 2) * 0.16
        rounded_box("Bar%d" % i, 0.09, hgt, 0.03, 0.03, location=(x, 0, 0.17), material=bar_mat)

    area_light("Key", (0, 1.5, 4.0), 3.0, 1.0, 60, rotation=(math.radians(-30), 0, 0))
    add_glow_compositor(size=glow_size, threshold=1.0)
    render(filename)


if __name__ == "__main__":
    if len(ARGS) > 2 and ARGS[2] == "logo":
        render_logo()
        render_logo("app_icon.png", 512, 8)
        sys.exit(0)
    render_display()
    render_bar("toolbar_bg.png", METAL, top_highlight=True)
    render_bar("bottombar_bg.png", tuple(c * 0.8 for c in METAL), top_highlight=False)
    render_button("btn_play_off.png", "play")
    render_button("btn_play_on.png", "play", PLAY_GLOW)
    render_button("btn_stop_off.png", "stop")
    render_button("btn_stop_on.png", "stop", STOP_GLOW)
    render_button("btn_off.png")
    render_button("btn_on.png", None, ACCENT)
    render_logo()
    render_logo("app_icon.png", 512, 8)   # ikona programa (exe, prečac na radnoj površini)
    print("[otkrivanje] gotovo:", OUT_DIR)
