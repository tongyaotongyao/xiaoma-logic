"""Import the pony gait body with UE 5.5 UnrealEditor-Cmd -run=pythonscript."""

from pathlib import Path

import unreal


NAME = "SK_PonyGaitBody"
DESTINATION = "/Game/Ponies"
MESH_PATH = f"{DESTINATION}/{NAME}.{NAME}"
SKELETON_PATH = f"{DESTINATION}/{NAME}_Skeleton.{NAME}_Skeleton"
SOURCE = Path(__file__).resolve().parents[1] / "Content/ImportSource/Ponies/SM_PonyGaitBody.glb"

PIVOTS_CM = {
    "Root": (0.0, 0.0, 0.0),
    "leg_front_left": (23.0, 30.0, 50.0),
    "leg_front_right": (-23.0, 30.0, 50.0),
    "leg_hind_left": (23.0, -38.0, 50.0),
    "leg_hind_right": (-23.0, -38.0, 50.0),
}
MATERIAL_NAMES = tuple(f"Pony_Blue_{part}" for part in ("Coat", "Hoof", "Saddle", "Trim", "Mane"))


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def load_asset(path, asset_type):
    asset = unreal.EditorAssetLibrary.load_asset(path)
    require(isinstance(asset, asset_type), f"Expected {asset_type.__name__} at {path}")
    return asset


def import_mesh():
    require(SOURCE.is_file(), f"Missing source GLB: {SOURCE}")
    pipeline = unreal.new_object(unreal.InterchangeGenericAssetsPipeline)
    meshes = pipeline.get_editor_property("mesh_pipeline")
    meshes.set_editor_property("import_static_meshes", False)
    meshes.set_editor_property("import_skeletal_meshes", True)
    meshes.set_editor_property("create_physics_asset", False)
    animation = pipeline.get_editor_property("animation_pipeline")
    animation.set_editor_property("import_animations", False)
    materials = pipeline.get_editor_property("material_pipeline")
    materials.set_editor_property("import_materials", False)
    materials.get_editor_property("texture_pipeline").set_editor_property("import_textures", False)

    params = unreal.ImportAssetParameters()
    params.set_editor_property("is_automated", True)
    params.set_editor_property("destination_name", NAME)
    params.set_editor_property("replace_existing", False)
    params.set_editor_property("override_pipelines", [unreal.SoftObjectPath(pipeline.get_path_name())])
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    source = manager.create_source_data(str(SOURCE))
    success, mesh = manager.import_asset(DESTINATION, source, params)
    require(success, f"Interchange could not import {SOURCE}")
    require(isinstance(mesh, unreal.SkeletalMesh) and mesh.get_path_name() == MESH_PATH,
            f"Interchange returned an unexpected mesh: {mesh}")
    return mesh


def xyz(vector):
    return vector.x, vector.y, vector.z


def validate_mesh(mesh, original):
    skeleton = mesh.get_editor_property("skeleton")
    require(skeleton and skeleton.get_path_name() == SKELETON_PATH, "Unexpected gait skeleton asset")

    component = unreal.SkeletalMeshComponent()
    component.set_skeletal_mesh_asset(mesh)
    bones = [str(component.get_bone_name(i)) for i in range(component.get_num_bones())]
    require(len(bones) == len(PIVOTS_CM) and set(bones) == set(PIVOTS_CM) and bones[0] == "Root",
            f"Unexpected gait bones: {bones}")
    for index, bone in enumerate(bones):
        if index:
            require(str(component.get_parent_bone(bone)) == "Root", f"{bone} is not a child of Root")
        position = xyz(component.get_ref_pose_position(index))
        require(max(abs(a - b) for a, b in zip(position, PIVOTS_CM[bone])) < 0.01,
                f"Unexpected reference pivot for {bone}: {position}")

    bounds, original_bounds = mesh.get_bounds(), original.get_bounds()
    for value, expected in ((bounds.origin, original_bounds.origin),
                            (bounds.box_extent, original_bounds.box_extent)):
        require(max(abs(a - b) for a, b in zip(xyz(value), xyz(expected))) < 0.05,
                f"Gait and original body bounds differ: {bounds} vs {original_bounds}")
    require(abs(bounds.origin.z - bounds.box_extent.z) < 0.01, f"Body is off the ground: {bounds}")
    return skeleton


def body_materials(mesh, materials, assign):
    slots = mesh.get_editor_property("materials")
    names = [str(slot.get_editor_property("material_slot_name")) for slot in slots]
    require(len(names) == len(materials) and set(names) == set(materials),
            f"Unexpected gait material slots: {names}")
    if assign:
        for name, slot in zip(names, slots):
            slot.set_editor_property("material_interface", materials[name])
        mesh.set_editor_property("materials", slots)
    for slot in mesh.get_editor_property("materials"):
        name = str(slot.get_editor_property("material_slot_name"))
        require(slot.get_editor_property("material_interface") == materials[name],
                f"Incorrect material for {name}")


def main():
    library = unreal.EditorAssetLibrary
    original_name = "Pony_Blue_Body"
    original = load_asset(f"{DESTINATION}/{original_name}.{original_name}", unreal.StaticMesh)
    materials = {name: load_asset(f"{DESTINATION}/{name}.{name}", unreal.MaterialInterface)
                 for name in MATERIAL_NAMES}
    already_imported = library.does_asset_exist(MESH_PATH)
    if already_imported:
        mesh = load_asset(MESH_PATH, unreal.SkeletalMesh)
    else:
        require(not library.does_asset_exist(SKELETON_PATH),
                f"{SKELETON_PATH} already exists without its mesh")
        mesh = import_mesh()

    skeleton = validate_mesh(mesh, original)
    body_materials(mesh, materials, assign=not already_imported)
    if not already_imported:
        for asset in (skeleton, mesh):
            require(library.save_loaded_asset(asset, only_if_is_dirty=False),
                    f"Could not save {asset.get_path_name()}")
    unreal.log(f"PONY_GAIT_BODY_IMPORT_OK {MESH_PATH}")


if __name__ == "__main__":
    main()
