# The Big Splash course furniture: hole signs, benches, ball washers, bins, bunker rakes, yardage posts and tee markers, on
# every course (OTGAmenities.cpp). Into /Game/BigSplashFurniture. Made by design/course-furniture/build_furniture.py (--game
# <folder>: <Piece>_<n>.fbx, 0 the whole one, 3 the simplest, and wood.png). Run with no editor open:
#   set OTG_FURNITURE=<that folder>, with logo.png in it too, then
#   UnrealEditor-Cmd OpenTeeGolf.uproject -ExecutePythonScript=<this file, copied to a path without spaces, make_cars.py beside it> -unattended -nullrhi
# (--set range, puttputt, boats, garden: the driving range's bays, putt-putt, Sink the boats and the planting of beds: any
# of the sets' files may be in the folder, the others' assets stay as they are)
# Front +X, up +Z, the ground at 0. Each one placed has six numbers of its own: the timber's colour and the enamel's.
import os, glob, unreal

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = open(os.path.join(HERE, "make_cars.py"), encoding="utf8").read()
os.environ["OTG_CARS"] = FROM = os.environ["OTG_FURNITURE"]
exec("DAMAGE_ONLY = False\n" + SRC[SRC.index("FROM = "):SRC.index("def body(")])          # (its tools: material, node, custom, finish)
exec(SRC[SRC.index("def bring("):SRC.index("# The drivable cart alone")])
ROOT, MATS, MESHES = ["/Game/BigSplashFurniture" + p for p in ("", "/Materials", "/Meshes")]
SCREEN = [1.0, .22, .07, .025]


def picture(file, name, colour):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=os.path.join(FROM, file), destination_path=MATS, destination_name=name, automated=True, replace_existing=True, save=True).items():
        t.set_editor_property(k, v)
    TOOLS.import_asset_tasks([t])
    x = unreal.load_asset(MATS + "/" + name)
    x.set_editor_property("srgb", colour)
    if not colour:
        x.set_editor_property("compression_no_alpha", False)
        x.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    EAL.save_loaded_asset(x)
    return x


def furniture():
    m = material("M_BS_Furniture")
    wood = node(m, unreal.MaterialExpressionTextureSample, -900, -400, texture=picture("wood.png", "T_BS_Wood", False),
                sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    # (Kind 1 enamel, 3 timber, 4 turf, 5 concrete, 0 as coloured. The timber: the board's own shade, the grain over it, a little grey where the sun gets it)
    c = custom(m, """
float enamel = saturate(1.0 - abs(Kind.x - 1.0)), timber = saturate(1.0 - abs(Kind.x - 3.0));
float turf = saturate(1.0 - abs(Kind.x - 4.0)), concrete = saturate(1.0 - abs(Kind.x - 5.0));
float3 own = pow(max(Col, 0.0), 2.2);
float3 plank = Timber * own * (1.0 / 0.72) * max(0.05, Grain.r * 2.6 - 0.6);
plank = lerp(plank, dot(plank, float3(0.3, 0.6, 0.1)) * 1.25, 0.16 * saturate(N.z));
own *= lerp(1.0, max(0.1, Grain.b * 2.6 - 0.35), turf) * lerp(1.0, Grain.a * 1.6 + 0.1, concrete);
Metallic = RM.y * (1.0 - timber);
Roughness = lerp(RM.x, 0.80 - 0.26 * Grain.g, timber);
return lerp(lerp(own, Enamel, enamel), plank, timber);""", {
        "Col": (node(m, VC, -900, -200), ""),
        "RM": (node(m, UV, -900, 0, coordinate_index=1), ""),
        "Kind": (node(m, UV, -900, 100, coordinate_index=2), ""),
        "Timber": (node(m, D3, -900, 200, data_index=0, const_default_value=unreal.LinearColor(.117, .054, .023, 1)), ""),
        "Enamel": (node(m, D3, -900, 350, data_index=3, const_default_value=unreal.LinearColor(.011, .047, .035, 1)), ""),
        "Grain": (wood, "RGBA"),
        "N": (node(m, unreal.MaterialExpressionVertexNormalWS, -900, 500), ""),
    }, F3, [("Metallic", F1), ("Roughness", F1)])
    return finish(m, (c, "return", MP.MP_BASE_COLOR), (c, "Metallic", MP.MP_METALLIC), (c, "Roughness", MP.MP_ROUGHNESS))


def garden():
    """the planting of beds: two-sided leaves the light comes through; Kind 6 is in the instance's own colour"""
    m = material("M_BS_Garden")
    m.set_editor_property("two_sided", True)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    c = custom(m, """
float3 own = pow(max(Col, 0.0), 2.2);
float petal = saturate(1.0 - abs(Kind.x - 6.0));
Roughness = RM.x;
float3 c = lerp(own, Own * own, petal);
Through = c * lerp(0.35, 0.5, petal);
return c;""", {
        "Col": (node(m, VC, -900, -200), ""),
        "RM": (node(m, UV, -900, 0, coordinate_index=1), ""),
        "Kind": (node(m, UV, -900, 100, coordinate_index=2), ""),
        "Own": (node(m, D3, -900, 350, data_index=3, const_default_value=unreal.LinearColor(.50, .03, .13, 1)), ""),
    }, F3, [("Roughness", F1), ("Through", F3)])
    return finish(m, (c, "return", MP.MP_BASE_COLOR), (c, "Roughness", MP.MP_ROUGHNESS), (c, "Through", MP.MP_SUBSURFACE_COLOR))


def badge():
    m = material("M_BS_FurnitureBadge")
    s = node(m, unreal.MaterialExpressionTextureSample, -500, 0, texture=picture("logo.png", "T_BS_FurnitureLogo", True))
    r = node(m, unreal.MaterialExpressionConstant, -500, 300, r=.22)
    return finish(m, (s, "RGB", MP.MP_BASE_COLOR), (r, "", MP.MP_ROUGHNESS))


unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
files = sorted(glob.glob(os.path.join(FROM, "*_0.fbx")))
# A boat-only import uses the existing shared material and leaves the other props untouched.
if files and all(os.path.basename(f).startswith("Boat") for f in files):
    OF = {"M_BS_Furniture": unreal.load_asset(MATS + "/M_BS_Furniture")}
    assert OF["M_BS_Furniture"], "Import the base furniture set first"
elif files and all(os.path.basename(f).startswith("Bed") for f in files):
    OF = {"M_BS_Garden": garden()}
else:
    OF = {"M_BS_Furniture": furniture(), "M_BS_Badge": badge()}
for first in files:
    name = "SM_BS_" + os.path.basename(first)[:-6]
    if EAL.does_asset_exist(MESHES + "/" + name):
        EAL.delete_asset(MESHES + "/" + name)
    m = bring(first, name, MESHES)
    lods = [f for f in (first[:-5] + "%d.fbx" % i for i in range(1, len(SCREEN))) if os.path.exists(f)]
    for i, f in enumerate(lods, 1):
        s = bring(f, "%s_%d" % (name, i), "/Game/Developers/FurnitureParts")
        assert SES.set_lod_from_static_mesh(m, i, s, 0, True) == i
    for i, slot in enumerate(m.get_editor_property("static_materials")):
        m.set_material(i, OF[str(slot.get_editor_property("imported_material_slot_name"))])
    SES.set_lod_screen_sizes(m, SCREEN[:len(lods) + 1])
    EAL.save_loaded_asset(m)
    b = m.get_bounding_box()
    unreal.log("[furniture] %s: %d slots, %s triangles, %d uvs, from %s to %s" % (
        name, len(m.get_editor_property("static_materials")), [m.get_num_triangles(i) for i in range(m.get_num_lods())],
        SES.get_num_uv_channels(m, 0), b.min, b.max))
EAL.delete_directory("/Game/Developers/FurnitureParts")
unreal.log("[furniture] done")
