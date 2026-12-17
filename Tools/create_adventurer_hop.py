"""Bake the selected low-bounce A gait on the Adventurer's existing rig."""
import math
from pathlib import Path
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from prepare_adventurer_herdsman import LIMBS, SIDES, ease, local_rotation, plant_boots


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "Content/ImportSource/Characters/Adventurer"
FPS = 24
MAX_HIP_STEP = .018  # Meters per authored frame.
GAITS = {
    # Frames, travel speed (m/s), support fraction, swing clearance, and hop height.
    "WalkHopA": (28, .90, .29, .066, .047),
    "RunHopA": (20, 2.30, .19, .071, .050),
}


def pose_at(name, phase):
    frames, speed, support, clearance, height = GAITS[name]
    stride = frames / FPS * speed
    beat = math.tau * phase
    elapsed = phase % .5
    flight = max(0., min(1., (elapsed - support) / (.5 - support)))
    apex = 4. * flight * (1. - flight)
    hop = height * apex
    landing = math.sin(math.pi * min(1., elapsed / (support * .60)))
    offset = (.004 * math.sin(beat), -.014, -.028 + hop - .024 * landing)
    rotations = {
        "hips": (1., .8 * math.sin(beat), 2. * math.sin(beat)),
        "spine": (4. - 2. * apex + 4. * landing, 0., -3. * math.sin(beat)),
        "chest": (-1. - 2. * apex, math.cos(beat), -4. * math.sin(beat)),
        "head": (-3. + 2. * apex - 3. * landing, -math.cos(beat), 2. * math.sin(beat)),
    }
    feet = {}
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

        # The shoulder drives the upper arm, with the elbow folding on the forward swing.
        arm = math.sin(math.pi * .5 * advance / (stride * support * .5))
        forward = max(0., -arm)
        rotations["shoulder" + side] = (10. * arm, 0., sign * 3. * apex)
        rotations["upperarm" + side] = (54. * arm - 5. - 4. * apex, -sign * 6., sign * 13.)
        rotations["lowerarm" + side] = (-20. - forward * 47., 0., 0.)
        rotations["hand" + side] = (-20. * forward + 12. * max(0., arm), 0., sign * 5.)
    return offset, rotations, feet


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

    def apply_pose(offset, rotations, feet):
        for pose in bones:
            pose.location = (0., 0., 0.)
            pose.scale = (1., 1., 1.)
            local_rotation(pose, rotations.get(pose.name, (0., 0., 0.)))
        plant_boots(rig, offset, feet)

    # Look ahead and ease into the lower pelvis position required for foot reach.
    # Lowering neighboring poses keeps the ankle targets reachable throughout the loop.
    reachable_heights = []
    for offset, rotations, feet in poses[:-1]:
        apply_pose(offset, rotations, feet)
        reachable_heights.append(hip.head.z)
    for frame, (offset, rotations, feet) in enumerate(poses):
        step = frame % frames
        smooth_height = min(height + MAX_HIP_STEP * min(abs(step - index), frames - abs(step - index))
                            for index, height in enumerate(reachable_heights))
        offset = (*offset[:2], smooth_height - hip.bone.head_local.z)
        apply_pose(offset, rotations, feet)
        transforms = {bone.name: bone.matrix @ rest[bone.name] for bone in bones}
        floor = min(sum((transforms[n] @ point).z * w for n, w in groups)
                    for point, groups in samples)
        if floor < 0.:
            hip.location += hip_axes @ Vector((0., 0., -floor))
            bpy.context.view_layer.update()
        hips.append(bones["hips"].head.z)
        boots.append(max(0., floor))
        for side, _ in SIDES:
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
    assert .03 < max(boots) < .09 and min(wrist) > .43, (name, max(boots), wrist)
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
