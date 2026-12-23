"""Import the generated overflow cake tile and build its runtime material.

Run in UnrealEditor-Cmd with -run=pythonscript -script=".../Tools/import_overflow_cake_tile.py".
Only the five named overflow-cake assets are saved.
"""
from pathlib import Path
import json
import struct

import unreal


DESTINATION = "/Game/Board"
SOURCE = Path(__file__).resolve().parents[1] / "Content" / "ImportSource" / "Board"
MESH = "SM_OverflowCakeTile"
MATERIAL = "M_OverflowCakeTile"
ATLAS = "T_OverflowCakeMasks"
NORMAL = "T_OverflowCakeNormal"
SURFACE = "T_OverflowCakeSurface"

SHADER = r"""
// UV1 stores the recipe ID and a height ramp. IDs 2-7 identify the piped patterns.
float part = floor(Recipe.x * 16);
float region = clamp(floor(Region + 0.5), 0, 5);
float3 cream = float3(0.94, 0.77, 0.57);
float peak = max(0.001, max(Flavor.r, max(Flavor.g, Flavor.b)));
float3 saturatedFlavor = pow(saturate(Flavor / peak), 1.38) * peak;
float3 icing = saturate(lerp(saturatedFlavor, cream, 0.19) + (Base - Flavor) * 0.87);
float variance = saturate(Variant) - 0.5;

bool cutFace = part < 0.5;
float band = 1.0 - Recipe.y;
band += 0.010 * sin(Surface.x * 31.415927 + variance * 3.0) + 0.005 * sin(Surface.x * 69.115038);
float butter = smoothstep(0.201, 0.216, band) * (1.0 - smoothstep(0.337, 0.355, band));
butter = max(butter, smoothstep(0.656, 0.675, band) * (1.0 - smoothstep(0.804, 0.825, band)));
float fruit = smoothstep(0.337, 0.355, band) * (1.0 - smoothstep(0.437, 0.456, band));
float spongeWeight = 1.0 - butter - fruit;
float2 quadrant = cutFace ? float2(butter >= 0.5, fruit > 0.5) : float2(1, 1);
float layerInterior = smoothstep(0.50, 0.86, max(spongeWeight, max(butter, fruit)));
// Gradients come from continuous coordinates so frac() does not blur the wrap seams.
float2 uvScale = cutFace ? float2(4.0, 1.24) :
                 part < 1.5 ? float2(1.18, 1.18) :
                 part < 7.5 ? float2(2.0, 0.36) : float2(4.0, 0.80);
float2 detail = Surface * uvScale + variance * float2(0.61, 0.23);
float2 dx = ddx(detail) * (960.0 / 2048.0);
float2 dy = ddy(detail) * (960.0 / 2048.0);
float2 microUV = quadrant * 0.5 + (32.0 + 960.0 * frac(detail)) / 2048.0;
float3 normal = UnpackNormalMap(Texture2DSampleGrad(NormalAtlas, NormalAtlasSampler, microUV, dx, dy)).xyz;
float3 response = Texture2DSampleGrad(SurfaceAtlas, SurfaceAtlasSampler, microUV, dx, dy).rgb;
float normalAmount = 0.78;
float contact = 0.0;
float specular = 0.29;
float3 result = lerp(cream, icing, 0.12);

if (cutFace)
{
    // Fade the microstructure over the thin blended edges between the fillings.
    response = lerp(float3(0.99, 0.80*spongeWeight + 0.67*butter + 0.45*fruit, 0.93),
                    response, layerInterior);
    normalAmount = layerInterior;
    specular = 0.24 + 0.11 * fruit;
    float lightSponge = (region == 2 || region >= 4) ? 1.0 : 0.0;
    float3 sponge = lerp(float3(0.34, 0.14, 0.042), float3(0.57, 0.33, 0.13), lightSponge);
    sponge *= lerp(0.54, 1.0, smoothstep(0.018, 0.16, band));
    float3 filling = lerp(saturatedFlavor * 0.63, float3(0.22, 0.052, 0.025), 0.36);
    float3 cheeseColor = lerp(float3(0.77, 0.55, 0.30), cream, smoothstep(0.48, 0.72, band));
    float3 cake = (sponge * spongeWeight + cheeseColor * butter + filling * fruit) * response.b;
    result = saturate(cake + (Base - Flavor) * 0.23);
}
else if (part < 1.5)
{
    float2 tile = float2(fmod(region, 4.0), floor(region / 4.0));
    float2 uv = (tile * 512.0 + 16.5 + saturate(Surface) * 479.0) / float2(2048, 1024);
    float mask = Texture2DSample(Atlas, AtlasSampler, uv).r;
    contact = 0.22 * mask;
    float edge = smoothstep(0.0, 0.07, 0.607 - max(abs(Surface.x-.5), abs(Surface.y-.5)));
    result = saturate(icing * lerp(0.962, response.b, edge) * (1.0 - 0.14*mask) + variance * 0.022);
}
else if (part < 7.5)
{
    float crest = smoothstep(0.0, 0.86, 1.0 - Recipe.y);
    float3 buttercream = lerp(icing * 0.76, cream, lerp(0.32, 0.76, crest));
    if (region >= 4)
    {
        // Caramel and mint-lime edges retain contrast on the lightest glazes.
        float3 tint = region == 4 ? float3(0.31, 0.113, 0.026) : float3(0.044, 0.27, 0.106);
        buttercream = lerp(tint + (Base - Flavor) * 0.64, icing,
                           lerp(0.14, 0.68, crest));
    }
    result = saturate(buttercream * response.b + (Base - Flavor) * 0.27 + variance * 0.023);
    contact = (1.0 - crest) * 0.12;
}
else
{
    float lip = smoothstep(0.0, 0.92, 1.0 - Recipe.y);
    float fade = smoothstep(0.0, 0.32, Surface.y);
    result = lerp(icing, cream, fade * (0.32 + lip * 0.17)) * lerp(0.962, response.b, fade);
    normalAmount *= lerp(0.80, 1.0, fade);
}
DetailNormal = normalize(lerp(float3(0, 0, 1), normal, normalAmount));
Roughness = saturate(response.g);
Occlusion = saturate(response.r * (1.0 - contact));
Specular = specular;
return result;
"""

PIPING_MASK = """
float part = floor(Recipe.x * 16.0);
float region = clamp(floor(Region + 0.5), 0.0, 5.0);
return part < 2.0 || part > 7.0 || part == region + 2.0 ? 1.0 : 0.0;
"""

ASSETS = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDIT = unreal.MaterialEditingLibrary


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def path(name):
    return f"{DESTINATION}/{name}.{name}"


def save(asset):
    require(ASSETS.save_loaded_asset(asset, only_if_is_dirty=False),
            f"Could not save {asset.get_path_name()}")


def import_texture(name, compression):
    source = SOURCE / f"{name}.png"
    with source.open("rb") as png:
        header = png.read(24)
    require(header[:16] == b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR" and
            struct.unpack(">2I", header[16:24]) == (2048, 1024 if name == ATLAS else 2048),
            f"{name} has unexpected PNG dimensions")
    task = unreal.AssetImportTask()
    task.filename = str(source)
    task.destination_path = DESTINATION
    task.automated = True
    task.replace_existing = True
    task.save = False
    TOOLS.import_asset_tasks([task])
    texture = ASSETS.load_asset(path(name))
    require(isinstance(texture, unreal.Texture2D), f"{name} was not imported")
    texture.set_editor_property("compression_settings", compression)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("flip_green_channel", False)
    for axis in ("address_x", "address_y"):
        texture.set_editor_property(axis, unreal.TextureAddress.TA_CLAMP)
    return texture


def build_material(atlas, normals, response):
    material = ASSETS.load_asset(path(MATERIAL)) if ASSETS.does_asset_exist(path(MATERIAL)) else (
        TOOLS.create_asset(MATERIAL, DESTINATION, unreal.Material, unreal.MaterialFactoryNew())
    )
    require(isinstance(material, unreal.Material), "Could not create the cake material")
    EDIT.delete_all_material_expressions(material)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    material.set_editor_property("tangent_space_normal", True)

    def node(cls, x, y, **properties):
        expression = EDIT.create_material_expression(material, cls, x, y)
        for name, value in properties.items():
            expression.set_editor_property(name, value)
        return expression

    color = unreal.LinearColor(.78, .28, .50, 1)
    atlas_sampler = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    inputs = {
        "Surface": node(unreal.MaterialExpressionTextureCoordinate, -700, -450, coordinate_index=0),
        "Recipe": node(unreal.MaterialExpressionTextureCoordinate, -700, -340, coordinate_index=1),
        "Base": node(unreal.MaterialExpressionVectorParameter, -700, -230,
                     parameter_name="Color", default_value=color),
        "Flavor": node(unreal.MaterialExpressionVectorParameter, -700, 10,
                       parameter_name="FlavorColor", default_value=color),
        "Region": node(unreal.MaterialExpressionScalarParameter, -700, 250,
                       parameter_name="CakeRegion", default_value=2.0),
        "Variant": node(unreal.MaterialExpressionScalarParameter, -700, 360,
                        parameter_name="CakePattern", default_value=.5),
        "Atlas": node(unreal.MaterialExpressionTextureObject, -700, 480,
                      texture=atlas, sampler_type=atlas_sampler),
        "NormalAtlas": node(unreal.MaterialExpressionTextureObject, -700, 590,
                            texture=normals, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL),
        "SurfaceAtlas": node(unreal.MaterialExpressionTextureObject, -700, 700,
                             texture=response, sampler_type=atlas_sampler),
    }
    pins = []
    for name in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    channels = (
        ("DetailNormal", unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.MaterialProperty.MP_NORMAL),
        ("Roughness", unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.MaterialProperty.MP_ROUGHNESS),
        ("Occlusion", unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.MaterialProperty.MP_AMBIENT_OCCLUSION),
        ("Specular", unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.MaterialProperty.MP_SPECULAR),
    )
    outputs = []
    for name, output_type, _ in channels:
        pin = unreal.CustomOutput()
        pin.set_editor_property("output_name", name)
        pin.set_editor_property("output_type", output_type)
        outputs.append(pin)
    cake = node(unreal.MaterialExpressionCustom, -340, -300, code=SHADER, inputs=pins,
                additional_outputs=outputs,
                output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                description="Cake layers with baked normal, roughness and micro-occlusion")
    for name, expression in inputs.items():
        require(EDIT.connect_material_expressions(expression, "", cake, name),
                f"Could not connect cake shader input {name}")

    mask_inputs = {"Recipe": inputs["Recipe"], "Region": inputs["Region"]}
    mask_pins = []
    for name in mask_inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        mask_pins.append(pin)
    mask = node(unreal.MaterialExpressionCustom, -230, 680, code=PIPING_MASK, inputs=mask_pins,
                output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                description="Select the raised piping for this cake region")
    for name, expression in mask_inputs.items():
        require(EDIT.connect_material_expressions(expression, "", mask, name),
                f"Could not connect piping mask input {name}")
    require(EDIT.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY_MASK),
            "Could not connect regional piping mask")

    require(EDIT.connect_material_property(cake, "", unreal.MaterialProperty.MP_BASE_COLOR),
            "Could not connect cake base color")
    for name, _, material_property in channels:
        require(EDIT.connect_material_property(cake, name, material_property),
                f"Could not connect cake {name}")
    EDIT.recompile_material(material)
    return material


def import_mesh():
    # Use a transient Interchange pipeline to keep the GLB's placeholder slot and UVs
    # while skipping generated glTF material and texture packages.
    pipeline = unreal.new_object(unreal.InterchangeGenericAssetsPipeline)
    materials = pipeline.get_editor_property("material_pipeline")
    materials.set_editor_property("import_materials", False)
    materials.get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
    meshes = pipeline.get_editor_property("mesh_pipeline")
    meshes.set_editor_property("build_nanite", False)
    meshes.set_editor_property("collision", False)

    params = unreal.ImportAssetParameters()
    params.set_editor_property("is_automated", True)
    params.set_editor_property("destination_name", MESH)
    params.set_editor_property("replace_existing", True)
    params.set_editor_property("override_pipelines", [unreal.SoftObjectPath(pipeline.get_path_name())])
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    source = manager.create_source_data(str(SOURCE / f"{MESH}.glb"))
    result = manager.import_asset(DESTINATION, source, params)
    # The Python wrapper returns the success flag and the imported object array.
    require(result[0] if isinstance(result, tuple) else result, "Interchange GLB import failed")
    mesh = ASSETS.load_asset(path(MESH))
    require(isinstance(mesh, unreal.StaticMesh), f"Could not load {path(MESH)}")
    return mesh


def source_triangle_count():
    with (SOURCE / f"{MESH}.glb").open("rb") as glb:
        magic, version, _, length, kind = struct.unpack("<4s4I", glb.read(20))
        require((magic, version, kind) == (b"glTF", 2, 0x4E4F534A), "Invalid GLB header")
        document = json.loads(glb.read(length))
    require(len(document["meshes"]) == 1 and len(document["materials"]) == 1,
            "Expected one GLB mesh and one material")
    primitive, = document["meshes"][0]["primitives"]
    require({"NORMAL", "TANGENT", "TEXCOORD_0", "TEXCOORD_1"} <= primitive["attributes"].keys(),
            "GLB is missing surface tangents or cake UVs")
    return document["accessors"][primitive["indices"]]["count"] // 3


def import_cake():
    triangles = source_triangle_count()
    for name in (ATLAS, NORMAL, SURFACE):
        require((SOURCE / f"{name}.png").is_file(), f"Missing generated {name}")
    mesh = import_mesh()
    require(len(mesh.static_materials) == 1, "Expected exactly one static mesh material slot")
    require(mesh.get_num_triangles(0) == triangles, "Imported triangle count differs from GLB")

    bounds = mesh.get_bounds()
    half, origin = bounds.box_extent, bounds.origin
    require(abs(origin.x) < .1 and abs(origin.y) < .1 and max(half.x, half.y) <= 50.01,
            f"Cake footprint must be centered and <= 100 cm, got {bounds}")
    require(abs(origin.z - half.z + 80) < .1 and 50 < origin.z + half.z <= 71,
            f"Cake base or frosting height is off the board datum, got {bounds}")

    masks = import_texture(ATLAS, unreal.TextureCompressionSettings.TC_MASKS)
    normals = import_texture(NORMAL, unreal.TextureCompressionSettings.TC_NORMALMAP)
    response = import_texture(SURFACE, unreal.TextureCompressionSettings.TC_MASKS)
    material = build_material(masks, normals, response)
    mesh.set_material(0, material)
    require(mesh.static_materials[0].material_interface == material, "Could not bind cake material")
    for asset in (masks, normals, response, material, mesh):
        save(asset)
    unreal.log(f"OVERFLOW_CAKE: {mesh.get_path_name()}, {triangles} triangles, "
               f"1 material {material.get_path_name()}, bounds {bounds}; "
               "tangent normal, roughness, AO, specular and regional opacity connected")


if __name__ == "__main__":
    import_cake()
