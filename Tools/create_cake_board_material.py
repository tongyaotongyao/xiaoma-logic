"""Bake cake textures with host Python (--bake); import with UnrealEditor-Cmd Python."""

import sys
from pathlib import Path


PACKAGE = "/Game/Board"
SOURCE = Path(__file__).resolve().parents[1] / "Content" / "ImportSource" / "Board"
NAME = "M_PipedCakeTile"
TOP = "T_CakePipedIcing"
SIDE = "T_CakeSpongeLayers"


def bake():
    import numpy as np
    from PIL import Image

    rng = np.random.default_rng(2871)

    def grain(width, height, frequency):
        seeds = rng.integers(0, 256, (max(2, frequency * height // width), frequency), dtype=np.uint8)
        image = Image.fromarray(seeds).resize((width, height), Image.Resampling.BICUBIC)
        return np.asarray(image, dtype=float) / 255.0 - 0.5

    def write(name, values):
        Image.fromarray(np.uint8(np.round(255 * np.clip(values, 0, 1)))).save(SOURCE / f"{name}.png")

    # Rounded-square centerline, with a continuous shell pattern around its four corners.
    size = 512
    y, x = np.mgrid[-0.5:0.5:complex(size), -0.5:0.5:complex(size)]
    radius = 0.079
    straight = 0.357
    u, v = np.abs(x), np.abs(y)
    dx, dy = u - straight, v - straight
    distance = np.hypot(np.maximum(dx, 0), np.maximum(dy, 0)) + np.minimum(np.maximum(dx, dy), 0) - radius
    quadrant = 2 * straight + np.pi * radius / 2
    corner = straight + radius * np.arctan2(np.maximum(dy, 0), np.maximum(dx, 1e-8))
    length = np.where(dy <= 0, v, np.where(dx <= 0, quadrant - u, corner))
    length = np.where((x < 0) == (y < 0), length, 2 * quadrant - length)
    length += np.where(y < 0, 2 * quadrant, 0)
    phase = np.mod(32 * length / (4 * quadrant), 1.0)

    # Offset the ridges across the shell to mimic the pull of a star piping tip.
    tail = np.sin(np.pi * phase) ** 0.65
    cross = distance / (0.027 + 0.014 * tail)
    shell = np.clip(1.0 - cross**2, 0, 1)
    fluting = 0.80 + 0.20 * np.cos(16 * cross + 5 * phase)
    relief = shell**1.4 * (0.46 + 0.54 * tail) * fluting
    grad_y, grad_x = np.gradient(relief)
    soft_grain = grain(size, size, 27) + 0.26 * grain(size, size, 230)
    center = 0.53 + 0.19 * soft_grain
    shade = 0.68 + 0.24 * relief - 2.8 * grad_x - 2.0 * grad_y
    icing_mask = np.clip((1 - np.abs(cross)) * 7.5, 0, 1)
    icing_shadow = np.clip(1 - np.abs(distance - 0.013) / 0.059, 0, 1) * (1 - icing_mask)
    write(TOP, np.stack((center, shade, icing_shadow, icing_mask), axis=-1))

    width, height = 512, 128
    z, s = np.mgrid[1:0:complex(height), 0:1:complex(width)]
    waviness = 0.014 * np.sin(s * np.pi * 10) + 0.010 * np.sin(s * np.pi * 22 + 0.8)
    layers = z + waviness
    fine = grain(width, height, 180)
    rough = grain(width, height, 72)
    # Build an irregular crumb from a second, finer field and small dark air pockets.
    pores = np.clip((-rough - 0.24) * 3.5, 0, 1)
    crumb = (1 + 0.26 * fine + 0.44 * rough - 0.58 * pores)[..., None]
    sponge = np.array([0.77, 0.54, 0.32]) * crumb
    crust = np.clip((0.13 - layers) * 7, 0, 0.48)[..., None]
    sponge *= 1 - crust
    filling = np.clip((layers - 0.38) * 55, 0, 1) * np.clip((0.56 - layers) * 55, 0, 1)
    cream = np.clip((layers - 0.78) * 18, 0, 1)
    filling_color = (0.94 + 0.06 * fine)[..., None] * np.array([0.90, 0.72, 0.50])
    cake = sponge * (1 - filling[..., None]) + filling_color * filling[..., None]
    frosting = (0.94 + 0.13 * fine)[..., None] * np.array([0.94, 0.87, 0.73])
    cake = cake * (1 - cream[..., None]) + frosting * cream[..., None]
    write(SIDE, cake)


SHADER = r"""
float3 p = Local * 0.01;
float4 icing = Texture2DSample(Top, TopSampler, saturate(p.xy + 0.5));
float horizontal = abs(p.x) > abs(p.y) ? p.y : p.x;
float layer = 0.5 - p.z + (Variant - 0.5) * 0.20 * saturate(1 - 4 * p.z * p.z);
float3 sponge = Texture2DSample(Side, SideSampler, saturate(float2(horizontal + 0.5, layer))).rgb;

// Keep the large icing face in the original region color, including hover and flash.
float3 face = Base * (0.88 + 0.24 * icing.r - 0.19 * icing.b);
float2 patternUV = p.xy * (8 + 3 * Variant) + float2(Variant * 7, Variant * 3);
float2 dotUV = frac(patternUV) - 0.5;
float dots = 1 - smoothstep(0.028, 0.061, dot(dotUV, dotUV));
float ribbons = 1 - smoothstep(0.065, 0.15, abs(frac(patternUV.x + patternUV.y * 0.48) - 0.5));
float centerMask = 1 - smoothstep(0.22, 0.34, max(abs(p.x), abs(p.y)));
float decoration = lerp(dots, ribbons, smoothstep(-0.05, 0.05, Flavor.r - Flavor.b));
face *= 1 + 0.15 * centerMask * decoration;
float3 pipingTint = lerp(float3(1.0, 0.90, 0.74), Flavor, 0.34);
float3 piping = lerp(Base, pipingTint, 0.48) * (0.64 + 0.55 * icing.g);
face = lerp(face, piping, icing.a * 0.90);
float3 cake = lerp(Base, sponge * (0.84 + 0.30 * Flavor), 0.44);
return lerp(cake, face, smoothstep(0.38, 0.49, p.z));
"""


def import_material():
    import unreal

    assets = unreal.EditorAssetLibrary
    edit = unreal.MaterialEditingLibrary

    def import_texture(name, srgb):
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(SOURCE / f"{name}.png"))
        task.set_editor_property("destination_path", PACKAGE)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        texture = assets.load_asset(f"{PACKAGE}/{name}")
        if not texture:
            raise RuntimeError(f"Could not import {name}")
        texture.set_editor_property("srgb", srgb)
        texture.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        if not assets.save_loaded_asset(texture, only_if_is_dirty=False):
            raise RuntimeError(f"Could not save {name}")
        return texture

    textures = [import_texture(TOP, False), import_texture(SIDE, True)]
    path = f"{PACKAGE}/{NAME}"
    material = assets.load_asset(path) if assets.does_asset_exist(path) else assets.duplicate_asset(
        "/Game/Materials/M_XiaomaTile", path
    )
    if not material:
        raise RuntimeError(f"Could not prepare {path}")

    def node(cls, x, y):
        return edit.create_material_expression(material, cls, x, y)

    def connect(source, target, pin=""):
        if not edit.connect_material_expressions(source, "", target, pin):
            raise RuntimeError(f"Could not connect {source.get_name()} to {pin}")

    prop = unreal.MaterialProperty.MP_BASE_COLOR
    base = edit.get_material_property_input_node(material, prop)
    if not base:
        raise RuntimeError("Missing baseline tile base color")

    def connect_variant(custom):
        inputs = custom.get_editor_property("inputs")
        if any(pin.get_editor_property("input_name") == "Variant" for pin in inputs):
            return
        variant = node(unreal.MaterialExpressionScalarParameter, -790, -565)
        variant.set_editor_property("parameter_name", "CakePattern")
        variant.set_editor_property("default_value", 0.5)
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", "Variant")
        custom.set_editor_property("inputs", [*inputs, pin])
        connect(variant, custom, "Variant")

    if isinstance(base, unreal.MaterialExpressionCustom):
        cake = base
    else:
        local = node(unreal.MaterialExpressionPreSkinnedPosition, -1050, -730)
        interpolated = node(unreal.MaterialExpressionVertexInterpolator, -790, -730)
        connect(local, interpolated)
        flavor = node(unreal.MaterialExpressionVectorParameter, -1050, -880)
        flavor.set_editor_property("parameter_name", "FlavorColor")
        flavor.set_editor_property("default_value", unreal.LinearColor(0.85, 0.55, 0.55, 1.0))
        rgb = node(unreal.MaterialExpressionComponentMask, -790, -880)
        for channel in ("r", "g", "b"):
            rgb.set_editor_property(channel, True)
        connect(flavor, rgb)

        top, side = [
            node(unreal.MaterialExpressionTextureObject, -790, -1030 - 165 * index)
            for index in range(len(textures))
        ]
        for expression, texture, sampler in zip(
            (top, side), textures, (unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR,
                                    unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        ):
            expression.set_editor_property("texture", texture)
            expression.set_editor_property("sampler_type", sampler)

        cake = node(unreal.MaterialExpressionCustom, -250, -730)
        cake.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        cake.set_editor_property("description", "Baked sponge layers and piped icing shells")
        inputs = {"Base": base, "Local": interpolated, "Flavor": rgb, "Top": top, "Side": side}
        pins = []
        for name in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        cake.set_editor_property("inputs", pins)
        for name, expression in inputs.items():
            connect(expression, cake, name)

        if not edit.connect_material_property(cake, "", prop):
            raise RuntimeError("Could not connect the cake base color")
    connect_variant(cake)
    cake.set_editor_property("code", SHADER)
    edit.recompile_material(material)
    if not assets.save_loaded_asset(material, only_if_is_dirty=False):
        raise RuntimeError(f"Could not save {path}")
    unreal.log(f"Saved {path}")


if __name__ == "__main__":
    if "--bake" in sys.argv:
        bake()
    else:
        import_material()
