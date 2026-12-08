import unreal

mat = unreal.load_asset("/Game/Materials/M_XiaomaStylized")
if isinstance(mat, unreal.Material):
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    unreal.MaterialEditingLibrary.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    unreal.log("Enabled used_with_instanced_static_meshes on M_XiaomaStylized")
