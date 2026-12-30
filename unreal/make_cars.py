# The Big Splash cars: parked cars of our own, for every course (OTGCars.cpp). Into /Game/BigSplashCars.
# Each car is a Blender script's work (design/car-sedan/build_car.py --game <folder> --lod 0..4 writes
# <Body>_<n>.fbx, 0 the whole car, 4 the simplest). Run with no editor open:
#   set OTG_CARS=<that folder>, with logo.png in it too, then
#   UnrealEditor-Cmd OpenTeeGolf.uproject -ExecutePythonScript=<this file, copied to a path without spaces> -unattended -nullrhi
# <that folder>/drive: the same car in pieces (--drive), for one that moves: SM_BS_<Body>Body, ...Wheel (its pivot is the
# axle: roll it about X; the right side's is the same one turned half round) and ...HubFL, FR, RL, RR (the brakes: steer, don't
# roll). Into /Drive, which isn't cooked until something uses it.
# The golf cart (build_cart.py, the same options) is one more of them: OTGAmenities.cpp parks it by the tees.
# A new car: its <Body>_0..4.fbx in the folder, and a line in OTGCars.cpp (Models).
import os, glob, unreal

FROM = os.environ["OTG_CARS"]
ROOT, MATS, MESHES = "/Game/BigSplashCars", "/Game/BigSplashCars/Materials", "/Game/BigSplashCars/Meshes"
SCREEN = [1.0, .32, .13, .055, .022]       # each version's size on screen
EAL, MEL, MP = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MaterialProperty
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def material(name):
    path = MATS + "/" + name
    if EAL.does_asset_exist(path):
        m = unreal.load_asset(path)
        MEL.delete_all_material_expressions(m)
        return m
    return TOOLS.create_asset(name, MATS, unreal.Material, unreal.MaterialFactoryNew())


def node(m, cls, x, y, **props):
    e = MEL.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def custom(m, code, inputs, out, extra=()):
    c = node(m, unreal.MaterialExpressionCustom, -400, 0)
    ins = []
    for n in inputs:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        ins.append(i)
    c.set_editor_property("inputs", ins)
    outs = []
    for n, t in extra:
        o = unreal.CustomOutput()
        o.set_editor_property("output_name", n)
        o.set_editor_property("output_type", t)
        outs.append(o)
    c.set_editor_property("additional_outputs", outs)
    c.set_editor_property("output_type", out)
    c.set_editor_property("code", code)
    for n, e in inputs.items():
        assert MEL.connect_material_expressions(e[0], e[1], c, n), n
    return c


def finish(m, *links):
    for e, pin, prop in links:
        assert MEL.connect_material_property(e, pin, prop), prop
    MEL.set_base_material_usage(m, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)
    return m


F1, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3
VC, UV, D1, D3 = (unreal.MaterialExpressionVertexColor, unreal.MaterialExpressionTextureCoordinate,
                  unreal.MaterialExpressionPerInstanceCustomData, unreal.MaterialExpressionPerInstanceCustomData3Vector)


def body():
    # colour from the vertices, except the paint: each car's own (OTGCars.cpp's five numbers a car)
    m = material("M_BS_Car")
    c = custom(m, """
float paint = saturate(1.0 - abs(Kind.x - 1.0)), rim = saturate(1.0 - abs(Kind.x - 2.0));
float3 own = pow(max(Col, 0.0), 2.2);
float3 base = lerp(own, Paint, paint);
base *= lerp(1.0, 0.07, rim * RimDark);
Metallic = lerp(RM.y, PaintMetal * 0.5, paint);
Roughness = lerp(RM.x, lerp(0.15, 0.20, PaintMetal), paint);
Glow = own * Kind.y * 2.0;
return base;""", {
        "Col": (node(m, VC, -900, -200), ""),
        "RM": (node(m, UV, -900, 0, coordinate_index=1), ""),
        "Kind": (node(m, UV, -900, 100, coordinate_index=2), ""),
        "Paint": (node(m, D3, -900, 200, data_index=0, const_default_value=unreal.LinearColor(.42, .43, .44, 1)), ""),
        "PaintMetal": (node(m, D1, -900, 350, data_index=3, const_default_value=1.0), ""),
        "RimDark": (node(m, D1, -900, 450, data_index=4, const_default_value=0.0), ""),
    }, F3, [("Metallic", F1), ("Roughness", F1), ("Glow", F3)])
    return finish(m, (c, "return", MP.MP_BASE_COLOR), (c, "Metallic", MP.MP_METALLIC), (c, "Roughness", MP.MP_ROUGHNESS),
                  (c, "Glow", MP.MP_EMISSIVE_COLOR))


def glass():
    # windows and lamp glass: the tint and how dark from the vertices, more mirror-like at a slant
    m = material("M_BS_Glass")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    v = node(m, VC, -900, 0)
    f = node(m, unreal.MaterialExpressionFresnel, -900, 200, exponent=4.0, base_reflect_fraction=0.0)
    c = custom(m, "Opacity = saturate(A + F * 0.6);\nreturn pow(max(Col, 0.0), 2.2);",
               {"Col": (v, ""), "A": (v, "A"), "F": (f, "")}, F3, [("Opacity", F1)])
    r = node(m, unreal.MaterialExpressionConstant, -400, 300, r=.04)
    return finish(m, (c, "return", MP.MP_BASE_COLOR), (c, "Opacity", MP.MP_OPACITY), (r, "", MP.MP_ROUGHNESS))


def badge():
    t = unreal.AssetImportTask()
    for k, v in dict(filename=os.path.join(FROM, "logo.png"), destination_path=MATS, destination_name="T_BS_Logo",
                     automated=True, replace_existing=True, save=True).items():
        t.set_editor_property(k, v)
    TOOLS.import_asset_tasks([t])
    m = material("M_BS_Badge")
    s = node(m, unreal.MaterialExpressionTextureSample, -500, 0, texture=unreal.load_asset(MATS + "/T_BS_Logo"))
    r = node(m, unreal.MaterialExpressionConstant, -500, 300, r=.16)
    return finish(m, (s, "RGB", MP.MP_BASE_COLOR), (r, "", MP.MP_ROUGHNESS))


def bring(file, name, folder):
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                     automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(k, v)
    d = ui.get_editor_property("static_mesh_import_data")
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, remove_degenerates=True,
                     vertex_color_import_option=unreal.VertexColorImportOption.REPLACE,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        d.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    for k, v in dict(filename=file, destination_path=folder, destination_name=name, automated=True, replace_existing=True, save=False, options=ui).items():
        t.set_editor_property(k, v)
    TOOLS.import_asset_tasks([t])
    m = unreal.load_asset(folder + "/" + name)
    assert m, "not imported: " + file
    return m


unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
OF = {"M_BS_Car": body(), "M_BS_Glass": glass(), "M_BS_Badge": badge()}
for first in sorted(glob.glob(os.path.join(FROM, "*_0.fbx")) + glob.glob(os.path.join(FROM, "drive", "*_0.fbx"))):
    folder = ROOT + "/Drive" if os.path.basename(os.path.dirname(first)) == "drive" else MESHES
    name = "SM_BS_" + os.path.basename(first)[:-6]
    if EAL.does_asset_exist(folder + "/" + name):
        EAL.delete_asset(folder + "/" + name)
    m = bring(first, name, folder)
    lods = [f for f in (first[:-5] + "%d.fbx" % i for i in range(1, len(SCREEN))) if os.path.exists(f)]
    for i, f in enumerate(lods, 1):
        s = bring(f, "%s_%d" % (name, i), "/Game/Developers/CarParts")
        assert SES.set_lod_from_static_mesh(m, i, s, 0, True) == i
    for i, slot in enumerate(m.get_editor_property("static_materials")):
        m.set_material(i, OF[str(slot.get_editor_property("imported_material_slot_name"))])
    SES.set_lod_screen_sizes(m, SCREEN[:len(lods) + 1])
    EAL.save_loaded_asset(m)
    b = m.get_bounding_box()
    unreal.log("[cars] %s: %d slots, %s triangles, %d uvs, from %s to %s" % (
        name, len(m.get_editor_property("static_materials")), [m.get_num_triangles(i) for i in range(m.get_num_lods())],
        SES.get_num_uv_channels(m, 0), b.min, b.max))
EAL.delete_directory("/Game/Developers/CarParts")
unreal.log("[cars] done")
