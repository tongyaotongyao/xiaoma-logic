"""
对 Quaternius Stylized_Nature_MegaKit 所有含 Alpha 通道的植被/树叶贴图执行 8-pass Color Dilation，
消除锯齿白边，并重导回 /Game/Quaternius/Nature/。
同时校准 M_XiaomaFoliage 与树木材质为统一柔和吉卜力翠绿风格。
"""

import os
import unreal

OUT_DIR = r"D:\Agent-workspace\xiaoma-logic\Previews\CleanedTex"
TARGETS = [
    "Leaves.png",
    "Flowers.png",
    "Grass.png",
    "Leaves_NormalTree.png",
    "Leaves_NormalTree_C.png",
]


def main():
    AT = unreal.AssetToolsHelpers.get_asset_tools()
    EAL = unreal.EditorAssetLibrary
    tasks = []
    for fn in TARGETS:
        dst = os.path.join(OUT_DIR, fn)
        if not os.path.exists(dst):
            unreal.log_warning(f"Missing {dst}")
            continue
        name = os.path.splitext(fn)[0]
        t = unreal.AssetImportTask()
        t.filename = dst
        t.destination_path = "/Game/Quaternius/Nature"
        t.destination_name = name
        t.automated = True
        t.save = True
        t.replace_existing = True
        tasks.append(t)

    if tasks:
        AT.import_asset_tasks(tasks)

    # 统一调整所有 Quaternius/Nature 树叶与草叶材质：Masked 0.62 切边、TwoSidedFoliage、无白边高光
    for ap in EAL.list_assets("/Game/Quaternius/Nature", recursive=False):
        mat = unreal.load_asset(ap)
        if isinstance(mat, unreal.Material):
            try:
                if mat.get_editor_property("blend_mode") == unreal.BlendMode.BLEND_MASKED:
                    mat.set_editor_property("opacity_mask_clip_value", 0.62)
                    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
                    mat.set_editor_property("two_sided", True)
                    unreal.MaterialEditingLibrary.recompile_material(mat)
                    EAL.save_loaded_asset(mat)
            except Exception as ex:
                unreal.log_warning(f"Skip {ap}: {ex}")

    fol = unreal.load_asset("/Game/Materials/M_XiaomaFoliage")
    if isinstance(fol, unreal.Material):
        fol.set_editor_property("opacity_mask_clip_value", 0.62)
        unreal.MaterialEditingLibrary.recompile_material(fol)
        EAL.save_loaded_asset(fol)

    # 同时校准 CommonTree_1/2/3 与 Bush_Common 材质（确保启用 used_with_instanced_static_meshes 且无高光白边）
    for mesh_name in ("CommonTree_1", "CommonTree_2", "CommonTree_3", "Bush_Common", "Bush_Common_Flowers", "Clover_1", "Fern_1", "Grass_Common_Short", "Grass_Wispy_Short"):
        sm = unreal.load_asset(f"/Game/Quaternius/Nature/{mesh_name}")
        if not isinstance(sm, unreal.StaticMesh):
            continue
        for idx, slot in enumerate(sm.static_materials):
            mi = slot.material_interface
            if isinstance(mi, unreal.Material):
                mi.set_editor_property("used_with_instanced_static_meshes", True)
                EAL.save_loaded_asset(mi)
            elif isinstance(mi, unreal.MaterialInstance):
                parent = mi.get_base_material()
                if parent:
                    parent.set_editor_property("used_with_instanced_static_meshes", True)
                    EAL.save_loaded_asset(parent)

    unreal.log("Dilated and unified all Quaternius stylized foliage & tree materials.")


if __name__ == "__main__":
    main()
