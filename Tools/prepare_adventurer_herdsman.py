"""Bind the licensed Riftfoundry GLB and author its gameplay clips.

Blender 4.0+ background: --python Tools/prepare_adventurer_herdsman.py --
path/to/original.glb
The checked-in Adventurer rig is the bone-roll reference. Keep the artist download outside versioned content.
"""
import json
import math
import struct
import sys
from pathlib import Path

import bpy
from mathutils import Euler, Quaternion, Vector


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "Content/ImportSource/Characters"
OUT = SOURCE / "Adventurer/Adventurer.glb"
CLIPS = ("Idle", "Walking_A", "Running_A", "Jump_Idle", "Interact",
         "Spellcast_Summon", "Hit_A", "Cheer")
FPS = 60
GAITS = {
    # (frames per cycle, metres per second, stance fraction, swing clearance)
    "Walking_A": (60, .90, .56, .065),
    "Running_A": (42, 2.30, .29, .116),
}
SIDES = ((".l", 1), (".r", -1))

# Landmarks measured on the artist GLB in metres, after glTF -> Blender conversion.
CENTRE = {
    "root": ((0, 0, 0), (0, 0, .1), None),
    "hips": ((0, -.107, .405), (0, -.117, .485), "root"),
    "spine": ((0, -.117, .485), (0, -.115, .580), "hips"),
    "chest": ((0, -.115, .580), (0, -.107, .698), "spine"),
    "head": ((0, -.107, .698), (0, -.105, 1.033), "chest"),
}
LIMBS = {
    "upperleg": ((.073, -.098, .407), (.087, -.101, .248), "hips"),
    "lowerleg": ((.087, -.101, .248), (.095, -.095, .085), "upperleg"),
    "foot": ((.095, -.095, .085), (.096, -.179, .041), "lowerleg"),
    "toes": ((.096, -.179, .041), (.097, -.235, .041), "foot"),
    "shoulder": ((.032, -.112, .646), (.116, -.112, .634), "chest"),
    "upperarm": ((.116, -.112, .634), (.192, -.118, .533), "shoulder"),
    "lowerarm": ((.192, -.118, .533), (.252, -.118, .455), "upperarm"),
    "hand": ((.252, -.118, .455), (.289, -.120, .415), "lowerarm"),
}


def smooth(value, start, end):
    t = min(1.0, max(0.0, (value - start) / (end - start)))
    return t * t * (3 - 2 * t)


def mix(a, b, alpha):
    return {a: 1 - alpha, b: alpha}


def weights(point):
    x, y, z = point
    side = ".l" if x >= 0 else ".r"
    x = abs(x)
    if z >= .715 or (z >= .690 and y >= .018):
        return {"head": 1.0}
    if z >= .658 and x < .08:
        return mix("chest", "head", smooth(z, .658, .715))
    # The wide cuff projects inward below the elbow. Separate it from the
    # hip pouch at the front, then blend along the wrist rather than height.
    arm_edge = .181 - .065 * smooth(z, .490, .650) + .60 * max(0., -y - .165)
    if .370 < z < .675 and x > arm_edge - .011:
        arm = smooth(x, arm_edge - .011, arm_edge + .011)
        if z < .489:
            wrist_offset = .60 * (x - .252) - .80 * (z - .455)
            influences = mix("lowerarm" + side, "hand" + side, smooth(wrist_offset, -.020, .024))
        elif z < .575:
            influences = mix("lowerarm" + side, "upperarm" + side, smooth(z, .498, .568))
        else:
            influences = mix("upperarm" + side, "shoulder" + side, smooth(z, .604, .656))
        body = "chest" if z >= .55 else "spine" if z >= .45 else "hips"
        return {**{name: value * arm for name, value in influences.items()}, body: 1 - arm}
    if z < .12:
        toes = smooth(-y, .152, .204) * (1 - smooth(z, .055, .10))
        shin = smooth(z, .06, .12)
        return {"foot" + side: (1 - shin) * (1 - toes),
                "toes" + side: (1 - shin) * toes, "lowerleg" + side: shin}
    if z < .314:
        return mix("lowerleg" + side, "upperleg" + side, smooth(z, .214, .288))
    if z < .455:
        return mix("upperleg" + side, "hips", smooth(z, .355, .445))
    if z < .565:
        return mix("hips", "spine", smooth(z, .447, .54))
    return mix("spine", "chest", smooth(z, .55, .627))


def make_rig(original):
    armature = bpy.data.armatures.new("AdventurerSkeleton")
    rig = bpy.data.objects.new("AdventurerRig", armature)
    bpy.context.scene.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    landmarks = dict(CENTRE)
    for side, sign in ((".l", 1), (".r", -1)):
        for name, (head, tail, parent) in LIMBS.items():
            landmarks[name + side] = (
                (sign * head[0], *head[1:]), (sign * tail[0], *tail[1:]),
                parent if parent in CENTRE else parent + side,
            )
    for name, (head, tail, parent) in landmarks.items():
        bone = armature.edit_bones.new(name)
        bone.head, bone.tail = head, tail
        bone.align_roll(original.data.bones[name].matrix_local.to_3x3().col[2])
        if parent:
            bone.parent = armature.edit_bones[parent]
    bpy.ops.object.mode_set(mode="OBJECT")
    return rig


def bind(mesh, rig):
    mesh.data.transform(mesh.matrix_world)
    mesh.matrix_world.identity()
    offset = min(v.co.z for v in mesh.data.vertices)
    groups = {bone.name: mesh.vertex_groups.new(name=bone.name) for bone in rig.data.bones}
    soles = []
    for v in mesh.data.vertices:
        v.co.z -= offset
        blend = {name: w for name, w in weights(v.co).items() if w > .001}
        total = sum(blend.values())
        blend = {name: weight / total for name, weight in blend.items()}
        for name, weight in blend.items():
            groups[name].add([v.index], weight, "REPLACE")
        if v.co.z < .024:
            soles.append((v.co.copy(), blend))
    assert len(soles) > 100
    assert all(v.groups for v in mesh.data.vertices)
    mesh.name = "Adventurer"
    mesh.data.name = "Adventurer"
    mesh.parent = rig
    modifier = mesh.modifiers.new("Adventurer Skin", "ARMATURE")
    modifier.object = rig
    # Keep the lowest representative points across the complete toe/heel surface.
    grid = {}
    for point, blend in soles:
        key = (round(point.x / .008), round(point.y / .008))
        if key not in grid or grid[key][0].z > point.z:
            grid[key] = point, blend
    return list(grid.values())



def ease(value):
    return value * value * (3 - 2 * value)


def local_rotation(pose, angles):
    rest = pose.bone.matrix_local.to_quaternion()
    motion = Euler(tuple(math.radians(a) for a in angles), "XYZ").to_quaternion()
    pose.rotation_mode = "QUATERNION"
    pose.rotation_quaternion = rest.inverted() @ motion @ rest


def world_rotation(pose, desired):
    rest = pose.bone.matrix_local.to_quaternion()
    parent = pose.parent
    basis = parent.matrix.to_quaternion() @ parent.bone.matrix_local.to_quaternion().inverted() @ rest
    pose.rotation_quaternion = basis.inverted() @ desired


def aim(pose, direction):
    rest = pose.bone.matrix_local.to_quaternion()
    axis = rest @ Vector((0, 1, 0))
    world_rotation(pose, axis.rotation_difference(direction.normalized()) @ rest)


def plant_boots(rig, offset, feet):
    bones = rig.pose.bones
    hip = bones["hips"]
    inverse_axes = hip.bone.matrix_local.to_quaternion().inverted()
    hip.location = inverse_axes @ Vector(offset)
    update = bpy.context.view_layer.update
    update()

    # Lower the pelvis when the short legs need extra reach.
    drop = 0.
    for side, _ in SIDES:
        upper, lower = bones["upperleg" + side], bones["lowerleg" + side]
        delta = upper.head - feet[side][0]
        reach = upper.bone.length + lower.bone.length - .004
        height = math.sqrt(max(.01, reach * reach - delta.xy.length_squared))
        drop = max(drop, delta.z - height)
    hip.location -= inverse_axes @ Vector((0, 0, drop))
    update()

    knees = {}
    for side, _ in SIDES:
        upper, lower = bones["upperleg" + side], bones["lowerleg" + side]
        line = feet[side][0] - upper.head
        direction = line.normalized()
        thigh, shin = upper.bone.length, lower.bone.length
        along = (thigh * thigh - shin * shin + line.length_squared) / (2 * line.length)
        forward = Vector((0, -1, 0))
        bend = (forward - direction * forward.dot(direction)).normalized()
        knees[side] = upper.head + direction * along + bend * math.sqrt(max(0., thigh * thigh - along * along))
        aim(upper, knees[side] - upper.head)
    update()
    for side, _ in SIDES:
        aim(bones["lowerleg" + side], feet[side][0] - knees[side])
    update()
    for side, _ in SIDES:
        foot = bones["foot" + side]
        roll = Quaternion((1, 0, 0), math.radians(feet[side][1]))
        world_rotation(foot, roll @ foot.bone.matrix_local.to_quaternion())
    update()


def gait_pose(name, phase):
    frames, speed, stance, clearance = GAITS[name]
    running = name == "Running_A"
    stride = speed * frames / FPS
    beat = phase * math.tau
    offset = (.012 * math.cos(beat), -.013 if running else 0.,
              -.024 - (.027 if running else .012) * math.cos(2 * (beat - math.pi * stance)))
    rotations = {
        "hips": (0, 2 * math.cos(beat), 5 * math.sin(beat)),
        "spine": (11 if running else 3, 0, -4 * math.sin(beat)),
        "chest": (4 if running else -1, 3 * math.cos(beat), -6 * math.sin(beat)),
        "head": (-9 if running else -1, -2 * math.cos(beat), 2 * math.sin(beat)),
    }
    feet = {}
    for side, sign in SIDES:
        step = (phase + (.5 if sign < 0 else 0)) % 1.
        if step < stance:
            # Advance backwards at the authored speed while the boot is planted.
            advance = stride * (stance * .5 - step)
            lift = roll = 0.
        else:
            swing = (step - stance) / (1 - stance)
            arc = math.sin(math.pi * swing)
            advance = stride * stance * (ease(swing) - .5)
            lift = clearance * arc * arc
            roll = (14 if running else 10) * math.sin(math.tau * swing) * arc
        x, y, z = LIMBS["foot"][0]
        feet[side] = (Vector((sign * x, y - advance, z + lift)), roll)
        arm = math.cos(math.tau * (step - stance * .5))
        rotations["upperarm" + side] = (arm * (22 if running else 13), -sign * 8, sign * 2)
        rotations["lowerarm" + side] = ((-37 if running else -14) - arm * 7, 0, 0)
        rotations["hand" + side] = (arm * 4, 0, 0)
    return offset, rotations, feet


# The cast reaches its forward accent at frame 31, when the cloud appears.
ACCENTS = {
    "Interact": (
        (0, {}),
        (9, {"drop": .02, "chest": (10, 0, 5), "head": (9, 0, -4),
             "upperarm.r": (-29, 17, 0), "lowerarm.r": (-34, 0, 0)}),
        (23, {"drop": .035, "chest": (16, 0, 9), "head": (12, 0, -6),
              "upperarm.r": (-53, 13, 0), "lowerarm.r": (-17, 0, 0),
              "upperarm.l": (10, -12, 0)}),
        (52, {}),
    ),
    "Spellcast_Summon": (
        (0, {}),
        (15, {"drop": .024, "chest": (-6, -6, -14), "head": (4, 0, 9),
              "shoulder.r": (0, 10, -8), "upperarm.r": (-65, 42, -18),
              "lowerarm.r": (-62, 0, -15), "hand.r": (8, -8, 15),
              "upperarm.l": (-12, -19, 3), "lowerarm.l": (-24, 0, 0)}),
        (31, {"drop": .037, "chest": (14, 5, 15), "head": (7, 0, -8),
              "upperarm.r": (-74, 20, 12), "lowerarm.r": (-15, 0, 7),
              "hand.r": (-13, 5, -12), "upperarm.l": (13, -24, 0)}),
        (44, {"drop": .021, "chest": (9, 3, 9), "head": (5, 0, -4),
              "upperarm.r": (-44, 18, 12), "lowerarm.r": (-26, 0, 0)}),
        (74, {}),
    ),
    "Hit_A": (
        (0, {}),
        (8, {"drop": .043, "chest": (-14, -7, 10), "head": (-12, 4, -5),
             "upperarm.l": (-22, -29, 4), "upperarm.r": (-34, 33, -5),
             "lowerarm.l": (-36, 0, 0), "lowerarm.r": (-41, 0, 0)}),
        (23, {"drop": .022, "chest": (8, 3, -5), "head": (8, 0, 3),
              "upperarm.l": (-15, -14, 0), "upperarm.r": (-15, 18, 0)}),
        (45, {}),
    ),
}


def action_pose(name, frame, frames):
    beat = frame / frames * math.tau
    jump = 0.
    if name in ACCENTS:
        keys = ACCENTS[name]
        (a, start), (b, end) = next((left, right) for left, right in zip(keys, keys[1:]) if frame <= right[0])
        alpha = ease((frame - a) / (b - a))
        offset = (0., -.014 * math.sin(frame / frames * math.pi),
                  -((1 - alpha) * start.get("drop", 0.) + alpha * end.get("drop", 0.)))
        rotations = {bone: Vector(start.get(bone, (0, 0, 0))).lerp(Vector(end.get(bone, (0, 0, 0))), alpha)
                     for bone in (start.keys() | end.keys()) - {"drop"}}
    elif name == "Jump_Idle":
        offset = (.012 * math.sin(beat), -.026, -.07 + .005 * math.cos(beat))
        rotations = {"spine": (12, 0, 0), "head": (-6, 4 * math.sin(beat), 0),
                     "upperarm.l": (-11, -32, 0), "upperarm.r": (-5, 29, 0),
                     "lowerarm.l": (-20, 0, 0), "lowerarm.r": (-20, 0, 0)}
    elif name == "Cheer":
        joy = .5 - .5 * math.cos(beat)
        jump = .15 * joy
        offset = (0., 0., -.035 * math.sin(beat) ** 2 + .14 * joy)
        rotations = {"chest": (-5 * joy, 0, 0), "head": (-9 * joy, 0, 3 * math.sin(beat)),
                     "upperarm.l": (-86 * joy, -46 * joy, 0), "upperarm.r": (-83 * joy, 49 * joy, 0),
                     "lowerarm.l": (-22 * joy, 0, 0), "lowerarm.r": (-24 * joy, 0, 0)}
    else:
        offset = (.005 * math.sin(beat), 0., -.012 + .004 * math.cos(beat))
        rotations = {"chest": (2 * math.cos(beat), 0, 2 * math.sin(beat)),
                     "head": (-1.5 * math.cos(beat), 2 * math.sin(beat), -2 * math.sin(beat)),
                     "upperarm.l": (2 * math.sin(beat), -6, 0), "upperarm.r": (-2 * math.sin(beat), 6, 0)}
    feet = {}
    for side, sign in SIDES:
        x, y, z = LIMBS["foot"][0]
        if name == "Jump_Idle":
            x += .020
            y += .072 * sign
        feet[side] = (Vector((sign * x, y, z + jump)), 0.)
    return offset, rotations, feet


def bake(rig, soles):
    data = rig.animation_data_create()
    bones = rig.pose.bones
    rest_inverse = {bone.name: bone.matrix_local.inverted() for bone in rig.data.bones}
    durations = {"Idle": 144, "Jump_Idle": 72, "Cheer": 72,
                 **{name: keys[-1][0] for name, keys in ACCENTS.items()}}
    for name in CLIPS:
        action = bpy.data.actions.new("Adventurer_" + name)
        data.action = action
        frames = GAITS[name][0] if name in GAITS else durations[name]
        contact = {side: [] for side, _ in SIDES}
        previous = {}
        for frame in range(frames + 1):
            offset, rotations, feet = (gait_pose(name, frame / frames) if name in GAITS
                                       else action_pose(name, frame, frames))
            for pose in bones:
                local_rotation(pose, rotations.get(pose.name, (0, 0, 0)))
            plant_boots(rig, offset, feet)
            matrices = {bone.name: bone.matrix @ rest_inverse[bone.name] for bone in bones}
            floor = min(sum((matrices[n] @ point).z * w for n, w in blend.items()) for point, blend in soles)
            if floor < 0.:
                hip = bones["hips"]
                hip.location += hip.bone.matrix_local.to_quaternion().inverted() @ Vector((0, 0, -floor))
                bpy.context.view_layer.update()
            for side, _ in SIDES:
                ankle, _ = feet[side]
                foot = bones["foot" + side]
                assert (foot.head.xy - ankle.xy).length < .002, (name, frame, side, foot.head, ankle)
                contact[side].append(foot.head.y)
            for pose in bones:
                if pose.name in previous:
                    rotation = pose.rotation_quaternion.copy()
                    rotation.make_compatible(previous[pose.name])
                    pose.rotation_quaternion = rotation
                previous[pose.name] = pose.rotation_quaternion.copy()
                pose.keyframe_insert(data_path="rotation_quaternion", frame=frame)
            bones["hips"].keyframe_insert(data_path="location", frame=frame)

        if name in GAITS:
            _, speed, stance, _ = GAITS[name]
            for side, sign in SIDES:
                samples = contact[side]
                first = 0 if sign > 0 else frames // 2
                last = first + math.ceil(stance * frames) - 1
                errors = [abs((samples[(i + 1) % frames] - samples[i % frames]) * FPS - speed)
                          for i in range(first, last)]
                assert max(errors) < .005, (name, side, errors)
            print(f"{name} stance verified: {speed * 100:.0f} cm/s at mesh scale 1", flush=True)
        for curve in action.fcurves:
            for key in curve.keyframe_points:
                key.interpolation = "LINEAR"
        data.action = None
        track = data.nla_tracks.new()
        track.name = name
        track.strips.new(name, 0, action)
        track.mute = True
    for track in data.nla_tracks:
        track.mute = False



def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = FPS
    bpy.ops.import_scene.gltf(filepath=str(OUT))
    original = next(obj for obj in bpy.context.scene.objects if obj.type == "ARMATURE")
    for obj in tuple(bpy.context.scene.objects):
        if obj.type == "MESH":
            bpy.data.objects.remove(obj, do_unlink=True)
    bpy.ops.import_scene.gltf(filepath=sys.argv[sys.argv.index("--") + 1])
    mesh = next(obj for obj in bpy.context.scene.objects if obj.type == "MESH")
    rig = make_rig(original)
    soles = bind(mesh, rig)
    mesh.hide_set(True)
    bake(rig, soles)
    mesh.hide_set(False)
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    rig.select_set(True)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=str(OUT), use_selection=True,
        export_morph=False, export_colors=False, export_animation_mode="NLA_TRACKS",
        export_frame_range=False)
    with OUT.open("rb") as stream:
        stream.seek(12)
        size, tag = struct.unpack("<I4s", stream.read(8))
        assert tag == b"JSON"
        document = json.loads(stream.read(size))
    parts = document["meshes"][0]["primitives"]
    assert len(document["meshes"]) == len(document["skins"]) == 1
    assert sum(document["accessors"][p["indices"]]["count"] // 3 for p in parts) == 299860
    assert all({"JOINTS_0", "WEIGHTS_0", "TEXCOORD_0"} <= p["attributes"].keys() for p in parts)
    assert {clip["name"] for clip in document["animations"]} == set(CLIPS)
    assert len(document["images"]) == 3 and OUT.stat().st_size < 100_000_000
    print("Adventurer verified", OUT.stat().st_size, flush=True)


if __name__ == "__main__":
    main()
