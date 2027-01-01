# The Big Splash cars: parked cars of our own, for every course (OTGCars.cpp). Into /Game/BigSplashCars.
# Each car is a Blender script's work (design/car-sedan/build_car.py --game <folder> --lod 0..4 writes
# <Body>_<n>.fbx, 0 the whole car, 4 the simplest). Run with no editor open:
#   set OTG_CARS=<that folder>, with logo.png in it too, then
#   UnrealEditor-Cmd OpenTeeGolf.uproject -ExecutePythonScript=<this file, copied to a path without spaces> -unattended -nullrhi
# <that folder>/drive: the same car in pieces (--drive), for one that moves: SM_BS_<Body>Body, ...Wheel (its pivot is the
# axle: roll it about X; the right side's is the same one turned half round) and ...HubFL, FR, RL, RR (the brakes: steer, don't
# roll). Into /Drive, cooked for the drivable cart.
# The golf cart (build_cart.py, the same options) is one more of them: OTGAmenities.cpp parks it by the tees.
# A new car: its <Body>_0..4.fbx in the folder, and a line in OTGCars.cpp (Models).
import os, glob, unreal

DAMAGE_ONLY = os.environ.get("OTG_ONLY") == "cartdamage"
FROM = "" if DAMAGE_ONLY else os.environ["OTG_CARS"]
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


def body(cart=False):
    # colour from the vertices, except the paint: each car's own (OTGCars.cpp's five numbers a car)
    m = material("M_BS_DamagedCar" if cart else "M_BS_Car")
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


def glass(cart=False):
    # windows and lamp glass: the tint and how dark from the vertices, more mirror-like at a slant
    m = material("M_BS_DamagedGlass" if cart else "M_BS_Glass")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    v = node(m, VC, -900, 0)
    f = node(m, unreal.MaterialExpressionFresnel, -900, 200, exponent=4.0, base_reflect_fraction=0.0)
    c = custom(m, "Opacity = saturate(A + F * 0.6);\nreturn pow(max(Col, 0.0), 2.2);",
               {"Col": (v, ""), "A": (v, "A"), "F": (f, "")}, F3, [("Opacity", F1)])
    r = node(m, unreal.MaterialExpressionConstant, -400, 300, r=.04)
    return finish(m, (c, "return", MP.MP_BASE_COLOR), (c, "Opacity", MP.MP_OPACITY), (r, "", MP.MP_ROUGHNESS))


def badge(cart=False):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=os.path.join(FROM, "logo.png"), destination_path=MATS, destination_name="T_BS_Logo",
                     automated=True, replace_existing=True, save=True).items():
        t.set_editor_property(k, v)
    if not cart:
        TOOLS.import_asset_tasks([t])
    m = material("M_BS_DamagedBadge" if cart else "M_BS_Badge")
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


# The drivable cart alone gets these variants. Per-instance floats 5..10
# carry nose, tail, left, right, total wear and loose-panel motion.
def cart_wear(m, kind):
    pos = node(m, unreal.MaterialExpressionPreSkinnedPosition, -1540, 800)
    corners = node(m, D3, -1470, 970, data_index=5, const_default_value=unreal.LinearColor(0,0,0,0))
    state = node(m, D3, -1470, 1120, data_index=8, const_default_value=unreal.LinearColor(0,0,0,0))
    sway = node(m, D3, -1470, 1290, data_index=11, const_default_value=unreal.LinearColor(0,0,0,0))
    inputs = {"LocalCm": (pos, ""), "Hits": (corners, ""), "Wear": (state, ""), "Sway": (sway, "")}
    # Body mesh axes in centimetres. +Y is forward, +X driver's left.
    # The drive mesh has a baked wheel and pedals. Collapse their vertices
    # only on active carts with the articulated replacements installed.
    inputs["Cockpit"] = (node(m,D1,-1470,2070,data_index=21,const_default_value=0.), "")
    bend = custom(m, """
float3 p = LocalCm;
if (Cockpit > .5) {
    if (distance(p,float3(27,23.5,94.5))<18.4)
        return float3(27,23.5,94.5)-p;
    if (p.x>18 && p.x<39 && abs(p.y-50)<3.6 && abs(p.z-42)<5.5)
        return float3(27,55,40)-p;
}
float endHit = lerp(Hits.y,Hits.x,step(0,p.y));
float flank = lerp(Wear.x,Hits.z,step(0,p.x));
float shell = 1-smoothstep(58,90,p.z);
float bumper = smoothstep(80,124,abs(p.y))*shell;
float crumple = endHit*bumper*(.67+.33*cos(p.x*.09+p.z*.16));
float rack = smoothstep(82,176,p.z)*smoothstep(.39,1,Wear.y);
float panel = smoothstep(39,60,abs(p.x))*shell;
float3 delta;
delta.x = -sign(p.x)*flank*panel*6 + rack*(Hits.z-Wear.x)*6;
delta.y = -sign(p.y)*crumple*13 + rack*(Hits.y-Hits.x)*8;
delta.z = -crumple*4 - rack*(4+3*p.x/60) + Wear.z*(bumper+panel);
// Mounted bags flex above the rear well. Club shafts move farther than the straps.
float bag = smoothstep(74,91,-p.y)*(1-smoothstep(35,40,abs(p.x)))*(1-smoothstep(158,172,p.z));
float shaft = smoothstep(117,150,p.z);
delta += bag*(smoothstep(45,125,p.z)+shaft*.85)*float3(Sway.xy,Sway.z*shaft);
return delta;
""", inputs, F3)
    to_world = node(m, unreal.MaterialExpressionTransform, -180, 770,
                    transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
                    transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    assert MEL.connect_material_expressions(bend, "", to_world, "")
    assert MEL.connect_material_property(to_world, "", MP.MP_WORLD_POSITION_OFFSET)
    if kind == "Badge":
        return
    local = node(m, unreal.MaterialExpressionVertexInterpolator, -1200, 650)
    assert MEL.connect_material_expressions(pos, "", local, "")
    inputs["LocalCm"] = (local, "")
    old = MEL.get_material_property_input_node(m, MP.MP_BASE_COLOR)
    inputs["Original"] = (old, "return")
    if kind == "Glass":
        # +X faces the driver's left, +Y forward. Only the lamp lenses
        # below the windshield receive the three dashboard light channels.
        lamps = node(m, D3, -1470, 1820, data_index=18, const_default_value=unreal.LinearColor(0,0,0,0))
        glow = custom(m, """
float3 p=PositionCm;
float lens = step(30,abs(p.x))*step(68,abs(p.y))*step(p.z,70);
float front=step(0,p.y);
float blink=step(.5,-sign(p.x)*Lamp.z);
float3 light=lerp(float3(1,.017,.006)*Lamp.y,float3(1,.87,.65)*Lamp.x,front);
return lens*lerp(light,float3(23,5.5,.06),blink);
""", {"PositionCm":(local,""),"Lamp":(lamps,"")}, F3)
        assert MEL.connect_material_property(glow, "", MP.MP_EMISSIVE_COLOR)
        inputs["Alpha"] = (old, "Opacity")
        cracked = custom(m, """
// Two impact stars at opposite edges, with fine branching fractures.
float fracture=0;
for(int k=0;k<2;++k){
    float2 v=LocalCm.xz-(k==0 ? float2(27,118) : float2(-29,148));
    float r=length(v), a=atan2(v.y,v.x)+k;
    float rays=abs(sin(4*a+.34*sin(7*a)+.045*sin(1.7*r)+.14*sin(.32*r)))*r;
    float web=abs(frac((r+.7*sin(6*a)+.3*sin(11*a))/3.6)-.5)*3.6;
    float span=saturate((Wear.y-.19-k*.39)*2.2)*(14+11*pow(abs(cos(3*a)),4));
    float fissure=1-smoothstep(.07,.35,min(rays,web+step(8,r)));
    fracture=max(fracture,fissure*saturate(span-r));
}
fracture*=step(85,LocalCm.z)*step(0,LocalCm.y);
Opacity=saturate(Alpha+fracture*.7);
return lerp(Original,float3(.74,.84,.87),fracture*.95);
""", inputs, F3, [("Opacity", F1)])
        assert MEL.connect_material_property(cracked, "return", MP.MP_BASE_COLOR)
        assert MEL.connect_material_property(cracked, "Opacity", MP.MP_OPACITY)
    else:
        # Per-instance dirt is anchored to the body and each rotating tire.
        inputs["Soil"] = (node(m,D3,-1470,1470,data_index=14,const_default_value=unreal.LinearColor(0,0,0,0)), "")
        inputs["Wheel"] = (node(m,D1,-1470,1610,data_index=17,const_default_value=0.), "")
        scraped = custom(m, """
float3 p=LocalCm;
float endMask=smoothstep(80,113,abs(p.y));
float sideMask=smoothstep(43,57,abs(p.x));
float hit=max(endMask*lerp(Hits.y,Hits.x,step(0,p.y)),sideMask*lerp(Wear.x,Hits.z,step(0,p.x)));
float u=lerp(p.y,p.x,endMask);
float h=p.z-.085*u+.4*sin(u*.23)+.06*sin(u*4.);
float scuff=1-smoothstep(.06,.39,abs(sin(h*3.9)+.25*sin(h*11.)));
float mask=saturate((hit*58+5-abs(u+13*sin(floor(h)*1.62)))*.24);
mask*=saturate(1-abs(h-41)/18)*saturate(hit*8);
float3 coat=lerp(Original,float3(.42,.37,.31),mask*(.16+.78*scuff));
float3 q=p+float3(1.7*sin(p.y*.36),1.4*sin(p.z*.67),.65*cos(p.x*1.1));
float clump=frac(sin(dot(floor(q*.36),float3(17.31,9.6,4.135)))*2145.17);
float grain=frac(sin(dot(floor(p*1.6),float3(5.34,7.483,11.745)))*651.93);
float spray=1-smoothstep(19,54,p.z+13*clump-6*grain);
float zone=lerp(spray,smoothstep(11,21,length(p.yz)),Wheel);
float mud=saturate(Soil.x*zone*2.2-.74*clump-.37*grain);
float sand=saturate(Soil.z*zone*1.6-.55*grain-.48*clump);
float clipping=frac(sin(dot(floor(p*float3(.78,.36,3.4)),float3(21.61,5.11,14.33)))*3192.47);
float grass=smoothstep(.92,1.,clipping+Soil.y*zone*.36)*zone*saturate(Soil.y*7.);
coat=lerp(coat,float3(.087,.042,.016)*(.62+.66*grain),mud);
coat=lerp(coat,float3(.50,.36,.18)*(.67+.56*grain),sand);
return lerp(coat,float3(.078,.146,.015)*(.41+grain),grass);
""", inputs, F3)
        assert MEL.connect_material_property(scraped, "", MP.MP_BASE_COLOR)


def cart_materials():
    m = material("M_BS_Cockpit")
    m.set_editor_property("two_sided", True)
    trim = node(m, VC, -700, 0)
    # Slight fill under the opaque canopy, especially on the pedals.
    fill = custom(m, "return Col*.052;", {"Col":(trim,"")}, F3)
    finish(m,(trim,"",MP.MP_BASE_COLOR),(trim,"A",MP.MP_ROUGHNESS),(fill,"",MP.MP_EMISSIVE_COLOR))
    # Driver mesh positions are local to each grip, in cm. Filter the
    # smallest leather pores and freckles when they drop below one pixel.
    m = material("M_BS_Driver")
    v = node(m, VC, -1100, 150)
    p = node(m, unreal.MaterialExpressionPreSkinnedPosition, -1450, 400)
    local = node(m, unreal.MaterialExpressionVertexInterpolator, -1030, 400)
    assert MEL.connect_material_expressions(p, "", local, "")
    finish_driver = custom(m, """
float3 q = Pos * float3(.91,1.14,1.);
float px = max(length(ddx(q)),length(ddy(q)));
float n = 0;
[unroll] for (int k=0;k<3;k++) {
    float scale = k==0 ? .74 : k==1 ? 3. : 9.;
    float3 grid = q*scale;
    float3 f = frac(grid);
    f=f*f*(3.-2.*f);
    float3 cell = floor(grid);
    float4 a = dot(cell,float3(1,37,163))+float4(0,1,37,38);
    float4 b = lerp(frac(sin(a)*14253.71),frac(sin(a+163.)*14253.71),f.z);
    n+=(lerp(lerp(b.x,b.y,f.x),lerp(b.z,b.w,f.x),f.y)-.5)*(1.-smoothstep(.55,2.,px*scale));
}
float skin = 1.-step(.54,Finish);
float3 freckles = q*2.;
float3 c = floor(freckles);
float seed = frac(sin(dot(c,float3(1.,19.,143.)))*42718.9);
float spot = (1.-smoothstep(.08,.31,length(frac(freckles)-.5)))*step(.8,seed);
float grain = n*lerp(.14,.21,skin)-skin*spot*.39*(1.-smoothstep(.09,.23,px));
Rough = clamp(Finish+.13*n,.39,.94);
return Albedo*(1.+grain);
""", {"Pos":(local,""),"Albedo":(v,""),"Finish":(v,"A")},F3,[("Rough",F1)])
    finish(m,(finish_driver,"return",MP.MP_BASE_COLOR),(finish_driver,"Rough",MP.MP_ROUGHNESS))
    m = material("M_BS_Raindrop")
    m.set_editor_property("two_sided", True)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    bead = custom(m, """
float2 p = Tex*2-1;
p.x *= 1.0-.21*p.y;
float r=length(p);
float glint=exp(-45*dot(p+float2(.32,.39),p+float2(.32,.39)));
float rim=smoothstep(.58,.88,r);
float caustic=smoothstep(.1,.73,p.y)*rim;
Opacity=Fade*(1-smoothstep(.83,1,r))*saturate(.09+.37*rim+.88*glint+.25*caustic);
return float3(.83,.93,1.)*(.012+.045*(1-rim)+glint*1.8+caustic*.75);
""", {"Tex":(node(m,UV,-830,0),""),"Fade":(node(m,VC,-830,180),"A")}, F3, [("Opacity",F1)])
    finish(m,(bead,"return",MP.MP_EMISSIVE_COLOR),(bead,"Opacity",MP.MP_OPACITY))
    m = material("M_BS_ChargePost")
    m.set_editor_property("two_sided", True)
    post = node(m, VC, -680, 0)
    lit = custom(m, "return Col*Glow*3.;", {"Col":(post,""),"Glow":(post,"A")}, F3)
    finish(m,(post,"",MP.MP_BASE_COLOR),(lit,"",MP.MP_EMISSIVE_COLOR))
    m = material("M_BS_CartSpray")
    m.set_editor_property("two_sided", True)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    color = node(m, VC, -400, 20)
    finish(m, (color, "", MP.MP_BASE_COLOR), (color, "A", MP.MP_OPACITY))
    for kind, make in (("Car",body), ("Glass",glass), ("Badge",badge)):
        m = make(True)
        cart_wear(m,kind)
        MEL.recompile_material(m)
        EAL.save_loaded_asset(m)
        unreal.log("[cart] Saved " + m.get_name())


if not DAMAGE_ONLY:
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
cart_materials()
