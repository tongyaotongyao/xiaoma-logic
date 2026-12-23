"""Import and verify the styled pony bodies with UE 5.5 -run=pythonscript."""

import sys
from pathlib import Path

import unreal


DESTINATION = "/Game/Ponies"
SKELETON_PATH = f"{DESTINATION}/SK_PonyGaitBody_Skeleton.SK_PonyGaitBody_Skeleton"
SOURCE = Path(__file__).resolve().parents[1] / "Content/ImportSource/Ponies"

PIVOTS_CM = {
    "Root": (0.0, 0.0, 0.0),
    "leg_front_left": (23.0, 30.0, 50.0),
    "leg_front_right": (-23.0, 30.0, 50.0),
    "leg_hind_left": (23.0, -38.0, 50.0),
    "leg_hind_right": (-23.0, -38.0, 50.0),
}
MATERIAL_PARTS = ("Coat", "Hoof", "Saddle", "Trim", "Mane")


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def load_asset(path, asset_type):
    asset = unreal.EditorAssetLibrary.load_asset(path)
    require(isinstance(asset, asset_type), f"Expected {asset_type.__name__} at {path}")
    return asset


def import_mesh(name, skeleton, reimport):
    path = SOURCE / f"{name}.glb"
    require(path.is_file(), f"Missing source GLB: {path}")
    pipeline = unreal.new_object(unreal.InterchangeGenericAssetsPipeline)
    shared = pipeline.get_editor_property("common_skeletal_meshes_and_animations_properties")
    shared.set_editor_property("skeleton", skeleton)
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
    params.set_editor_property("destination_name", name)
    params.set_editor_property("replace_existing", reimport)
    params.set_editor_property("override_pipelines", [unreal.SoftObjectPath(pipeline.get_path_name())])
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    source = manager.create_source_data(str(path))
    imported = manager.import_asset(DESTINATION, source, params)
    require(len(imported) == 1 and isinstance(imported[0], unreal.SkeletalMesh)
            and imported[0].get_path_name() == f"{DESTINATION}/{name}.{name}",
            f"Interchange could not import {path}: {imported}")
    return imported[0]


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
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from import_split_ponies import COLORS, import_split_ponies

    reimport = "--styles" in sys.argv[1:]
    import_split_ponies(reimport=("--styles",) if reimport else ())
    skeleton = load_asset(SKELETON_PATH, unreal.Skeleton)
    for color in COLORS:
        original = load_asset(f"{DESTINATION}/Pony_{color}_Body", unreal.StaticMesh)
        materials = {f"Pony_{color}_{part}": load_asset(f"{DESTINATION}/Pony_{color}_{part}",
                                                       unreal.MaterialInterface)
                     for part in MATERIAL_PARTS}
        name = f"SK_PonyGaitBody_{color}"
        mesh_path = f"{DESTINATION}/{name}.{name}"
        already_imported = library.does_asset_exist(mesh_path)
        needs_import = reimport or not already_imported
        if needs_import:
            mesh = import_mesh(name, skeleton, reimport=already_imported)
        else:
            mesh = load_asset(mesh_path, unreal.SkeletalMesh)
        validate_mesh(mesh, original)
        body_materials(mesh, materials, assign=needs_import)
        if needs_import:
            require(library.save_loaded_asset(mesh, only_if_is_dirty=False), f"Could not save {mesh_path}")
        unreal.log(f"PONY_GAIT_BODY_IMPORT_OK {mesh_path}")


if __name__ == "__main__":
    main()
