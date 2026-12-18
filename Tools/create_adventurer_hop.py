"""Bake the selected low-bounce A gait on the Adventurer's existing rig."""
import math
from pathlib import Path
import sys

import bpy
from mathutils import Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from prepare_adventurer_herdsman import LIMBS, SIDES, ease, local_rotation, plant_boots


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "Content/ImportSource/Characters/Adventurer"
FPS = 24
MAX_HIP_STEP = .018  # Meters per authored frame.
BONE_AXIS = Vector((0., 1., 0.))
GAITS = {
    # Frames, travel speed (m/s), support fraction, swing clearance, and hop height.
    "WalkHopA": (28, .90, .29, .066, .047),
    "RunHopA": (20, 2.30, .19, .071, .050),
}


def pose_at(name, phase):
    frames, speed, support, clearance, height = GAITS[name]
    running = name == "RunHopA"
    stride = frames / FPS * speed
    beat = math.tau * phase
    counterturn = math.cos(beat - .14)
    elapsed = phase % .5
    flight = max(0., min(1., (elapsed - support) / (.5 - support)))
    apex = 4. * flight * (1. - flight)
    hop = height * apex
    landing = math.sin(math.pi * min(1., elapsed / (support * .60)))
    # Briefly tuck on landing, then spend the bounce opening into a deeper backward lean.
    compress = landing * landing
    open_chest = math.sin(math.pi * flight)
    if running:
        # A shared half-cycle keeps the landing and release continuous across both footfalls.
        contact_phase = 2. * (elapsed - support * .30)
        compress = .5 + .5 * math.cos(math.tau * contact_phase)
        open_chest = 1. - compress
    weight_shift = math.cos(beat - .16)
    offset = (.011 * weight_shift, -.042, -.005 + hop - .012 * landing)
    rotations = {
        "hips": (1. + 1.6 * compress - 1.2 * open_chest, -3.2 * weight_shift, -5.5 * counterturn),
        "spine": (1. + 4. * compress - 6. * open_chest, 2.4 * counterturn, 2.5 * counterturn),
        "chest": (-1. + 3. * compress - 5. * open_chest, 4.4 * counterturn, 7.5 * counterturn),
        "head": (-5. * compress + 7. * open_chest, -4. * math.cos(beat - .30),
                 -6. * math.cos(beat - .26)),
    }
    feet = {}
    arm_motion = {}
    for side, sign in SIDES:
        step = (phase - (.5 if sign < 0 else 0.)) % 1.
        if step < support:
            advance = stride * (support * .5 - step)
            lift = roll = 0.
        else:
            swing = (step - support) / (1. - support)
            arc = math.sin(math.pi * swing)
            advance = stride * support * (ease(swing) - .5)
            lift = clearance * arc**1.5
            roll = 14. * math.sin(math.tau * swing) * arc
        x, y, z = LIMBS["foot"][0]
        feet[side] = Vector((sign * x, y - advance, z + lift + hop)), roll

        # Drive the sleeve and upper arm from the shoulder. Open the elbow
        # near the back of the swing and turn its bend plane away from the bag.
        lead = sign * math.cos(beat)
        elbow_fold = .5 + .5 * lead
        rear_reach = ease(max(0., min(1., (lead - .26) / .66)))
        arm_swing = 33. if running else 28.
        rear_extension = 70. if running else 78.
        rear_swivel = 48. if running else 72.
        rotations["shoulder" + side] = (12. * lead, sign * (7. * lead - 3. * open_chest),
                                        sign * (31. * lead + 2. * open_chest))
        rotations["upperarm" + side] = (arm_swing * lead + 4. - 2. * open_chest,
                                        -sign * (6. + 5. * open_chest), sign * 6.)
        elbow_pitch = min(0., -12. - 94. * elbow_fold + rear_extension * rear_reach)
        rotations["lowerarm" + side] = (elbow_pitch, 0., 0.)
        # Let the forearm turn the palm as the elbow opens and folds. The
        # aligned wrist adds a small delayed bend and a little extra roll.
        wrist_phase = beat if sign > 0 else beat - math.pi
        arm_motion[side] = (
            sign * rear_swivel * rear_reach,
            sign * (7. + 19. * lead),
            6.5 * math.sin(wrist_phase - .28),
            sign * 4. * math.sin(wrist_phase - .62),
        )
    return offset, rotations, feet, arm_motion


def boot_samples(mesh):
    names = {group.index: group.name for group in mesh.vertex_groups}
    samples = {}
    for vertex in mesh.data.vertices:
        point = vertex.co
        if point.z >= .027:
            continue
        key = round(point.x / .012), round(point.y / .012)
        if key not in samples or point.z < samples[key][0].z:
            samples[key] = point.copy(), [(names[g.group], g.weight) for g in vertex.groups]
    return list(samples.values())


def bake_clip(rig, samples, name):
    data = rig.animation_data_create()
    data.action = bpy.data.actions.new(name)
    bones = rig.pose.bones
    rest = {bone.name: bone.matrix_local.inverted() for bone in rig.data.bones}
    previous = {}
    hips = []
    boots = []
    hand_tracks = {side: [] for side, _ in SIDES}
    frames = GAITS[name][0]
    poses = [pose_at(name, frame / frames) for frame in range(frames + 1)]
    hip = bones["hips"]
    hip_axes = hip.bone.matrix_local.to_quaternion().inverted()
    wrist_axes = {}
    for side, _ in SIDES:
        forearm_rest = bones["lowerarm" + side].bone.matrix_local.to_quaternion()
        hand_rest = forearm_rest.inverted() @ bones["hand" + side].bone.matrix_local.to_quaternion()
        aligned_hand = (hand_rest @ BONE_AXIS).rotation_difference(BONE_AXIS) @ hand_rest
        bend_axis = forearm_rest.inverted() @ Vector((1., 0., 0.))
        bend_axis.y = 0.
        wrist_axes[side] = hand_rest.inverted(), aligned_hand, bend_axis.normalized()

    def apply_pose(offset, rotations, feet, arm_motion):
        for pose in bones:
            pose.location = (0., 0., 0.)
            pose.scale = (1., 1., 1.)
            local_rotation(pose, rotations.get(pose.name, (0., 0., 0.)))
        for side, (swivel, turn, bend, roll) in arm_motion.items():
            inverse_rest, aligned_hand, bend_axis = wrist_axes[side]
            upperarm = bones["upperarm" + side]
            upperarm.rotation_quaternion = upperarm.rotation_quaternion @ Quaternion(BONE_AXIS, math.radians(swivel))
            forearm = bones["lowerarm" + side]
            forearm.rotation_quaternion = forearm.rotation_quaternion @ Quaternion(BONE_AXIS, math.radians(turn))
            bones["hand" + side].rotation_quaternion = (
                inverse_rest @ Quaternion(bend_axis, math.radians(bend))
                @ aligned_hand @ Quaternion(BONE_AXIS, math.radians(roll)))
        plant_boots(rig, offset, feet)

    # Look ahead and ease into the lower pelvis position required for foot reach.
    # Lowering neighboring poses keeps the ankle targets reachable throughout the loop.
    reachable_heights = []
    for pose in poses[:-1]:
        apply_pose(*pose)
        reachable_heights.append(hip.head.z)
    for frame, (offset, rotations, feet, arm_motion) in enumerate(poses):
        step = frame % frames
        smooth_height = min(height + MAX_HIP_STEP * min(abs(step - index), frames - abs(step - index))
                            for index, height in enumerate(reachable_heights))
        offset = (*offset[:2], smooth_height - hip.bone.head_local.z)
        apply_pose(offset, rotations, feet, arm_motion)
        transforms = {bone.name: bone.matrix @ rest[bone.name] for bone in bones}
        floor = min(sum((transforms[n] @ point).z * w for n, w in groups)
                    for point, groups in samples)
        if floor < 0.:
            hip.location += hip_axes @ Vector((0., 0., -floor))
            bpy.context.view_layer.update()
        hips.append(bones["hips"].head.z)
        boots.append(max(0., floor))
        chest = bones["chest"]
        facing = chest.matrix.to_quaternion() @ rest["chest"].to_quaternion() @ Vector((0., -1., 0.))
        for side, _ in SIDES:
            along_arm = (bones["lowerarm" + side].head - bones["upperarm" + side].head).normalized()
            along_forearm = bones["hand" + side].head - bones["lowerarm" + side].head
            toward_front = facing - along_arm * facing.dot(along_arm)
            assert along_forearm.dot(toward_front) >= -1e-5, (name, frame, side, "elbow hyperextension")
            hand_tracks[side].append(bones["hand" + side].tail.y)
        for pose in bones:
            rotation = pose.rotation_quaternion.copy()
            if pose.name in previous:
                rotation.make_compatible(previous[pose.name])
            previous[pose.name] = rotation
            pose.rotation_quaternion = rotation
            pose.keyframe_insert(data_path="rotation_quaternion", frame=frame)
        bones["hips"].keyframe_insert(data_path="location", frame=frame)

    action = data.action
    for curve in action.fcurves:
        for key in curve.keyframe_points:
            key.interpolation = "LINEAR"
    wrist = [max(track) - min(track) for track in hand_tracks.values()]
    hips_span = max(hips) - min(hips)
    max_hip_step = max(abs(after - before) for before, after in zip(hips, hips[1:]))
    assert .03 < max(boots) < .09 and min(wrist) > .36, (name, max(boots), wrist)
    assert any(boots[frame] < .002 for frame in range(frames))
    assert max_hip_step < .023, (name, max_hip_step)
    print(f"HOP_METRICS {name} duration={frames/FPS:.3f}s hips_span={hips_span*100:.2f}cm "
          f"max_hip_step={max_hip_step*100:.2f}cm lowest_boot_peak={max(boots)*100:.2f}cm "
          f"wrists={wrist[0]*100:.2f}/{wrist[1]*100:.2f}cm", flush=True)
    data.action = None
    track = data.nla_tracks.new()
    track.name = name
    track.strips.new(name, 0, action)
    track.mute = True


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = FPS
    bpy.ops.import_scene.gltf(filepath=str(SOURCE / "Adventurer.glb"))
    rig = next(obj for obj in scene.objects if obj.type == "ARMATURE")
    mesh = next(obj for obj in scene.objects if obj.type == "MESH")
    rig.animation_data_clear()
    samples = boot_samples(mesh)
    if not samples:
        raise RuntimeError("No skinned boot points found")
    for name in GAITS:
        bake_clip(rig, samples, name)
    for track in rig.animation_data.nla_tracks:
        track.mute = False
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.gltf(
        filepath=str(SOURCE / "WalkHopA.glb"), use_selection=True, export_materials="NONE",
        export_morph=False, export_colors=False, export_animation_mode="NLA_TRACKS",
        export_frame_range=False,
    )


if __name__ == "__main__":
    main()
