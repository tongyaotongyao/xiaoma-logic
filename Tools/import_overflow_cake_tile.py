"""Import the generated overflow cake tile and build its runtime material.

Run in UnrealEditor-Cmd with -run=pythonscript -script=".../Tools/import_overflow_cake_tile.py".
Only the three named overflow-cake assets are saved.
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

SHADER = r"""
// UV1.x is a per-face recipe ID. UV0 holds projected cake coordinates.
float part = floor(Recipe.x * 8);
float region = clamp(floor(Region + 0.5), 0, 5);
float3 cream = float3(1.0, 0.86, 0.69);
float peak = max(0.001, max(Flavor.r, max(Flavor.g, Flavor.b)));
float3 saturatedFlavor = pow(saturate(Flavor / peak), 1.38) * peak;
float3 icing = saturate(lerp(saturatedFlavor, cream, 0.075) + (Base - Flavor) * 0.87);
float variance = saturate(Variant) - 0.5;

// Atlas tiles are 512 pixels with a 16-pixel gutter. Map between texel centers.
float2 tileSize = float2(512.0, 512.0);
float2 atlasSize = float2(2048.0, 1024.0);
float2 atlasInset = float2(16.5, 16.5);
float3 result = lerp(cream, icing, 0.12);

if (part < 0.5)
{
    float2 cut = saturate(Surface);
    float2 crumbUV = (float2(2.0, 1.0) * tileSize + atlasInset + cut * 479.0) / atlasSize;
    float crumb = Texture2DSample(Atlas, AtlasSampler, crumbUV).r;
    // These are the study's vanilla, fruit preserve and sponge elevations.
    float band = 1.0 - cut.y;
    band += 0.009 * sin(cut.x * 31.415927 + variance * 3.0) + 0.004 * sin(cut.x * 69.115038);
    float butter = smoothstep(0.201, 0.216, band) * (1.0 - smoothstep(0.337, 0.355, band));
    butter = max(butter, smoothstep(0.656, 0.675, band) * (1.0 - smoothstep(0.804, 0.825, band)));
    float fruit = smoothstep(0.337, 0.355, band) * (1.0 - smoothstep(0.437, 0.456, band));
    float lightSponge = (region == 2 || region >= 4) ? 1.0 : 0.0;
    float3 sponge = lerp(float3(0.20, 0.083, 0.040), float3(0.47, 0.25, 0.10), lightSponge);
    sponge *= (0.54 + 0.72 * crumb) * lerp(0.58, 1.0, smoothstep(0.025, 0.15, band));
    float3 filling = lerp(Flavor * 0.56, float3(0.17, 0.038, 0.024), 0.24) * (0.83 + 0.20 * crumb);
    float3 cake = lerp(lerp(sponge, cream * (0.89 + 0.13 * crumb), butter), filling, fruit);
    result = saturate(cake + (Base - Flavor) * 0.23);
}
else if (part < 1.5)
{
    float2 tile = float2(fmod(region, 4.0), floor(region / 4.0));
    float2 top = (saturate(Surface) - 0.5) * (1.0 + 0.04 * variance) + 0.5;
    float2 uv = (tile * tileSize + atlasInset + top * 479.0) / atlasSize;
    float mask = Texture2DSample(Atlas, AtlasSampler, uv).r;
    float offset = Texture2DSample(Atlas, AtlasSampler, uv + float2(3.0, 3.0) / atlasSize).r;
    float3 ink = lerp(icing, cream, 0.49);
    if (region >= 4)
    {
        ink = lerp(icing, saturatedFlavor * 0.38, 0.59);
    }
    result = saturate(lerp(icing, ink, mask * 0.88) + (mask - offset) * 0.13);
}
else
{
    // The cream blends into the top and lightens where it gathers on the side.
    result = lerp(icing, cream, smoothstep(0.0, 0.9, 1.0 - Surface.y) * 0.32);
}
return result;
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


def import_atlas():
    task = unreal.AssetImportTask()
    task.filename = str(SOURCE / f"{ATLAS}.png")
    task.destination_path = DESTINATION
    task.automated = True
    task.replace_existing = True
    task.save = False
    TOOLS.import_asset_tasks([task])
    texture = ASSETS.load_asset(path(ATLAS))
    require(isinstance(texture, unreal.Texture2D), "Mask atlas was not imported")
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    texture.set_editor_property("srgb", False)
    for axis in ("address_x", "address_y"):
        texture.set_editor_property(axis, unreal.TextureAddress.TA_CLAMP)
    return texture


def build_material(texture):
    material = ASSETS.load_asset(path(MATERIAL)) if ASSETS.does_asset_exist(path(MATERIAL)) else (
        TOOLS.create_asset(MATERIAL, DESTINATION, unreal.Material, unreal.MaterialFactoryNew())
    )
    require(isinstance(material, unreal.Material), "Could not create the cake material")
    EDIT.delete_all_material_expressions(material)
    material.set_editor_property("two_sided", True)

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
                      texture=texture, sampler_type=atlas_sampler),
    }
    pins = []
    for name in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    cake = node(unreal.MaterialExpressionCustom, -340, -300, code=SHADER, inputs=pins,
                output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                description="Overflow icing, baked layers and regional top piping")
    for name, expression in inputs.items():
        require(EDIT.connect_material_expressions(expression, "", cake, name),
                f"Could not connect cake shader input {name}")

    # Separate the soft satin icing from the rough sponge with the same face IDs.
    recipe_x = node(unreal.MaterialExpressionComponentMask, -420, 360, r=True)
    require(EDIT.connect_material_expressions(inputs["Recipe"], "", recipe_x, ""),
            "Could not connect recipe coordinate")
    roughness = node(unreal.MaterialExpressionLinearInterpolate, 70, 410,
                     const_a=.70, const_b=.34)
    # The glaze and cream share a satin finish across their seam.
    sponge_zero = node(unreal.MaterialExpressionSubtract, -300, 410, const_b=1.0 / 16)
    require(EDIT.connect_material_expressions(recipe_x, "", sponge_zero, "A"),
            "Could not set sponge roughness origin")
    ramp = node(unreal.MaterialExpressionMultiply, -170, 410, const_b=8.0)
    require(EDIT.connect_material_expressions(sponge_zero, "", ramp, "A"),
            "Could not scale roughness ramp")
    clamped = node(unreal.MaterialExpressionSaturate, -90, 290)
    require(EDIT.connect_material_expressions(ramp, "", clamped, ""), "Could not clamp roughness ramp")
    require(EDIT.connect_material_expressions(clamped, "", roughness, "Alpha"),
            "Could not connect recipe roughness")

    require(EDIT.connect_material_property(cake, "", unreal.MaterialProperty.MP_BASE_COLOR),
            "Could not connect cake base color")
    require(EDIT.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS),
            "Could not connect cake roughness")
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
    require("TEXCOORD_1" in primitive["attributes"], "GLB is missing its cake part UVs")
    return document["accessors"][primitive["indices"]]["count"] // 3


def import_cake():
    triangles = source_triangle_count()
    require((SOURCE / f"{ATLAS}.png").is_file(), "Missing generated cake atlas")
    mesh = import_mesh()
    require(len(mesh.static_materials) == 1, "Expected exactly one static mesh material slot")
    require(mesh.get_num_triangles(0) == triangles, "Imported triangle count differs from GLB")

    bounds = mesh.get_bounds()
    half, origin = bounds.box_extent, bounds.origin
    require(abs(origin.x) < .1 and abs(origin.y) < .1 and max(half.x, half.y) <= 50.01,
            f"Cake footprint must be centered and <= 100 cm, got {bounds}")
    require(abs(origin.z - half.z + 80) < .1 and 50 < origin.z + half.z <= 71,
            f"Cake base or frosting height is off the board datum, got {bounds}")

    texture = import_atlas()
    material = build_material(texture)
    mesh.set_material(0, material)
    require(mesh.static_materials[0].material_interface == material, "Could not bind cake material")
    for asset in (texture, material, mesh):
        save(asset)
    unreal.log(f"OVERFLOW_CAKE: {mesh.get_path_name()}, {triangles} triangles, "
               f"1 material {material.get_path_name()}, bounds {bounds}")


if __name__ == "__main__":
    import_cake()
