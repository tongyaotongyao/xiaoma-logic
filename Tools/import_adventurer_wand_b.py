"""Import the Wand B take and reimport only Adventurer's skinned mesh in UE 5.5."""

import json
from pathlib import Path

import unreal


DESTINATION = "/Game/Characters/Adventurer"
SOURCE = Path(__file__).resolve().parents[1] / "Content/ImportSource/Characters/Adventurer"
CLIP = "Spellcast_WandB"
SOCKET = "WandGrip"
FPS = 24
LAST_FRAME = 57
EXISTING_CLIPS = (
    "Cheer", "Hit_A", "Idle", "Interact", "Jump_Idle", "RunHopA", "Running_A",
    "Spellcast_Summon", "WalkHopA", "Walking_A",
)
LIBRARY = unreal.EditorAssetLibrary


def load(name):
    return LIBRARY.load_asset(f"{DESTINATION}/{name}.{name}")


def import_source(filename, skeleton, reimport=None):
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    common = pipeline.get_editor_property("common_skeletal_meshes_and_animations_properties")
    common.set_editor_property("skeleton", skeleton)
    common.set_editor_property("import_only_animations", reimport is None)
    animation = pipeline.get_editor_property("animation_pipeline")
    animation.set_editor_property("import_animations", reimport is None)
    animation.set_editor_property("add_curve_metadata_to_skeleton", False)
    animation.set_editor_property("custom_bone_animation_sample_rate", FPS)
    if reimport is None:
        # UE 5.5's glTF translator rounds its reported stop time up at 30 Hz.
        animation.set_editor_property("animation_range", unreal.InterchangeAnimationRange.SET_RANGE)
        animation.set_editor_property("frame_import_range", unreal.Int32Interval(0, LAST_FRAME))
    material = pipeline.get_editor_property("material_pipeline")
    material.set_editor_property("import_materials", False)
    material.get_editor_property("texture_pipeline").set_editor_property("import_textures", False)

    params = unreal.ImportAssetParameters()
    params.set_editor_property("is_automated", True)
    params.set_editor_property("replace_existing", True)
    if reimport:
        params.set_editor_property("reimport_asset", reimport)
    params.set_editor_property("override_pipelines", [unreal.SoftObjectPath(pipeline.get_path_name())])
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    data = unreal.InterchangeManager.create_source_data(str(SOURCE / filename))
    if not manager.import_asset(DESTINATION, data, params):
        raise RuntimeError(f"Interchange import failed for {filename}")


def require_near(actual, expected, epsilon, label):
    if (actual - expected).length() > epsilon:
        raise RuntimeError(f"{label}: got {actual}, expected {expected}")


def set_socket(mesh, evidence):
    socket, _ = mesh.find_socket_and_index(SOCKET)
    new_socket = socket is None
    if new_socket:
        socket = unreal.new_object(unreal.SkeletalMeshSocket, outer=mesh, name=SOCKET)
    socket.modify()
    if new_socket:
        # The socket identity fields are read-only in the editor property API.
        library = unreal.get_default_object(unreal.SystemLibrary)
        library.call_method("SetNamePropertyByName", args=(socket, "SocketName", SOCKET))
        library.call_method("SetNamePropertyByName", args=(socket, "BoneName", evidence["bone"]))
    socket.set_editor_property("relative_location", unreal.Vector(*evidence["location_cm"]))
    socket.set_editor_property("relative_rotation", unreal.Quat(*evidence["quaternion_xyzw"]).rotator())
    socket.set_editor_property("relative_scale", unreal.Vector(1., 1., 1.))
    if new_socket:
        mesh.add_socket(socket)


def verify(mesh, skeleton, clip, evidence, material_paths):
    if mesh.get_editor_property("skeleton") != skeleton or clip.get_editor_property("skeleton") != skeleton:
        raise RuntimeError("Adventurer and Wand B must share the original skeleton")
    if {str(name) for name in mesh.get_all_morph_target_names()} != {"RelaxedHands", "WandGripRight"}:
        raise RuntimeError(f"Unexpected Adventurer morphs: {mesh.get_all_morph_target_names()}")
    if get_material_paths(mesh) != material_paths:
        raise RuntimeError("Adventurer's material slots changed during import")
    for name in EXISTING_CLIPS:
        existing = load(name)
        if not isinstance(existing, unreal.AnimSequence) or existing.get_editor_property("skeleton") != skeleton:
            raise RuntimeError(f"Missing or incompatible original clip {name}")

    length = clip.get_play_length()
    frames = unreal.AnimationLibrary.get_num_frames(clip)
    if abs(length - LAST_FRAME / FPS) > 1e-5 or frames != LAST_FRAME:
        raise RuntimeError(f"Expected {LAST_FRAME} frames at {FPS} fps, got {frames} frames in {length}s")

    socket, _ = mesh.find_socket_and_index(SOCKET)
    hand = evidence["bone"]
    if socket is None or str(socket.get_editor_property("bone_name")) != hand:
        raise RuntimeError(f"WandGrip must be attached to {hand}")
    relative = socket.get_editor_property("relative_location")
    rotation = socket.get_editor_property("relative_rotation").quaternion()
    require_near(relative, unreal.Vector(*evidence["location_cm"]), 1e-4, "WandGrip location")
    axis = unreal.Vector(0., 0., 1.)
    require_near(rotation.rotate_vector(axis),
                 unreal.Quat(*evidence["quaternion_xyzw"]).rotate_vector(axis), 1e-4, "WandGrip axis")

    component = unreal.SkeletalMeshComponent()
    component.set_skeletal_mesh_asset(mesh)
    reference = unreal.Transform()
    name = hand
    while str(name) != "None":
        index = component.get_bone_index(name)
        if index < 0:
            break
        reference = unreal.MathLibrary.compose_transforms(reference, component.get_ref_pose_transform(index))
        name = component.get_parent_bone(name)
    require_near(reference.translation, unreal.Vector(*evidence["ue_hand_ref_location_cm"]),
                 .01, "UE vs GLB hand reference pose")
    require_near(reference.rotation.rotate_vector(axis),
                 unreal.Quat(*evidence["ue_hand_ref_quaternion_xyzw"]).rotate_vector(axis),
                 .001, "UE vs GLB hand reference axis")

    options = unreal.AnimPoseEvaluationOptions()
    options.set_editor_property("optional_skeletal_mesh", mesh)
    options.set_editor_property("evaluation_type", unreal.AnimDataEvalType.RAW)
    release = evidence["release_frame"] - 1
    poses = [
        clip.get_anim_pose_at_frame(frame, options).get_bone_pose(hand, unreal.AnimPoseSpaces.WORLD)
        for frame in (0, release, LAST_FRAME)
    ]
    first, cast, last = poses
    require_near(first.translation, last.translation, .01, "Wand B first/last hand")
    require_near(first.rotation.rotate_vector(axis), last.rotation.rotate_vector(axis),
                 .001, "Wand B first/last hand axis")
    cast_grip = unreal.MathLibrary.transform_location(cast, relative)
    require_near(cast_grip, unreal.Vector(*evidence["release_grip_origin_cm"]),
                 .03, "UE vs Blender frame 44 grip origin")
    require_near(cast.rotation.rotate_vector(rotation.rotate_vector(axis)), unreal.Vector(*evidence["release_tip_axis"]),
                 .001, "UE vs Blender frame 44 tip axis")
    unreal.log(f"WAND_B_VALIDATED {length:.6f}s {frames} intervals {skeleton.get_path_name()} "
               f"{hand}/{SOCKET} {relative} release={cast_grip}")


def get_material_paths(mesh):
    return [slot.material_interface.get_path_name() for slot in mesh.get_editor_property("materials")]


def enable_grip_material():
    instance = load("Material_001")
    if not isinstance(instance, unreal.MaterialInstanceConstant):
        raise RuntimeError("Missing Adventurer's original material instance")
    project_template = f"{DESTINATION}/MI_AdventurerMorph"
    project_base = f"{DESTINATION}/M_AdventurerMorph"
    template = load("MI_AdventurerMorph") if LIBRARY.does_asset_exist(project_template) else None
    base = load("M_AdventurerMorph") if LIBRARY.does_asset_exist(project_base) else None
    if not template:
        template = LIBRARY.duplicate_asset(
            "/InterchangeAssets/gltf/MaterialInstances/MI_Default_Opaque_DS", project_template)
    if not base:
        base = LIBRARY.duplicate_asset("/InterchangeAssets/gltf/M_Default", project_base)
    if not template or not base:
        raise RuntimeError("Could not copy Adventurer's glTF material template")
    if not base.get_editor_property("used_with_morph_targets"):
        base.set_editor_property("used_with_morph_targets", True)
        unreal.MaterialEditingLibrary.recompile_material(base)
    for child, parent in ((template, base), (instance, template)):
        if child.get_editor_property("parent") != parent:
            unreal.MaterialEditingLibrary.set_material_instance_parent(child, parent)
    for material in (base, template, instance):
        if not LIBRARY.save_loaded_asset(material, only_if_is_dirty=False):
            raise RuntimeError(f"Could not save {material.get_path_name()}")
    unreal.log("WAND_B_MATERIAL_VALIDATED")


def main():
    mesh = load("Adventurer")
    skeleton = load("Adventurer_Skeleton")
    if not isinstance(mesh, unreal.SkeletalMesh) or mesh.get_editor_property("skeleton") != skeleton:
        raise RuntimeError("Missing Adventurer mesh or original skeleton")
    evidence = json.loads((SOURCE / f"{CLIP}.json").read_text(encoding="utf-8"))
    material_paths = get_material_paths(mesh)
    if material_paths != [f"{DESTINATION}/Material_001.Material_001"]:
        raise RuntimeError(f"Unexpected original Adventurer material: {material_paths}")
    validate_only = "-wandbvalidateonly" in unreal.SystemLibrary.get_command_line().lower().split()
    if not validate_only:
        if not LIBRARY.does_asset_exist(f"{DESTINATION}/{CLIP}"):
            import_source(f"{CLIP}.glb", skeleton)
        import_source("Adventurer.glb", skeleton, reimport=mesh)
        set_socket(mesh, evidence)

    clip = load(CLIP)
    if not isinstance(clip, unreal.AnimSequence):
        raise RuntimeError(f"Missing {CLIP} animation")
    verify(mesh, skeleton, clip, evidence, material_paths)
    if not validate_only:
        enable_grip_material()
        for asset in (mesh, clip):
            if not LIBRARY.save_loaded_asset(asset, only_if_is_dirty=False):
                raise RuntimeError(f"Could not save {asset.get_path_name()}")
        unreal.log("WAND_B_SAVED")


if __name__ == "__main__":
    main()
