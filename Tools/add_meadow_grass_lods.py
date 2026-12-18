"""Run with UnrealEditor-Cmd -ExecutePythonScript to update the meadow grass LODs."""

import unreal


def main():
    grass = unreal.load_asset("/Game/PolyHaven/grass_medium_02")
    subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if not grass or not subsystem:
        raise RuntimeError("The meadow grass and Static Mesh Editor are required")

    lod0_triangles = grass.get_num_triangles(0)
    options = unreal.StaticMeshReductionOptions(
        auto_compute_lod_screen_size=False,
        reduction_settings=[
            unreal.StaticMeshReductionSettings(percent_triangles=1.0, screen_size=1.0),
            unreal.StaticMeshReductionSettings(percent_triangles=0.30, screen_size=0.065),
            unreal.StaticMeshReductionSettings(percent_triangles=0.12, screen_size=0.028),
        ],
    )
    if subsystem.set_lods(grass, options) != 3:
        raise RuntimeError("Failed to build the grass LODs")
    triangles = [grass.get_num_triangles(lod) for lod in range(grass.get_num_lods())]
    if triangles[0] != lod0_triangles or not triangles[0] > triangles[1] > triangles[2] > 0:
        raise RuntimeError(f"Unexpected grass LODs: {triangles}")
    if not unreal.EditorAssetLibrary.save_loaded_asset(grass, only_if_is_dirty=False):
        raise RuntimeError("Failed to save grass LODs")
    unreal.log(f"MEADOW_GRASS_LODS {triangles}")


main()
