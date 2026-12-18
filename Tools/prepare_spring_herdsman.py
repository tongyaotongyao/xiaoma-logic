"""Convert Blender Studio's Spring to a skinned game mesh with KayKit clips.

Run with Blender in background mode, opening the official spring.blend first.
Pass the path to KayKit's Skeleton_Rogue.glb after --. The source film model
and original viewport hair meshes supply the complete character geometry.
"""
import json
import struct
import sys
from collections import defaultdict
from pathlib import Path
from tempfile import TemporaryDirectory

import bpy
from mathutils import Vector, geometry
from mathutils.bvhtree import BVHTree


CLIPS = ("Idle", "Walking_A", "Running_A", "Jump_Idle", "Interact",
         "Spellcast_Summon", "Hit_A", "Cheer")
JOINTS = {
    "hips": ("pelvis_def", "root"), "spine": ("spine_1_def", "hips"),
    "chest": ("spine_3_def", "spine"), "head": ("head_def_mstr", "chest"),
}
for side in ("l", "r"):
    suffix = side.upper()
    for joint, bone, parent in (
        ("upperleg", "thigh_def", "hips"), ("lowerleg", "shin_def", "upperleg"),
        ("foot", "foot_def", "lowerleg"), ("toes", "toe_1_def", "foot"),
        ("shoulder", "clavi_def", "chest"), ("upperarm", "arm_def", "shoulder"),
        ("lowerarm", "forearm_def", "upperarm"), ("hand", "hand_def", "lowerarm"),
    ):
        JOINTS[f"{joint}.{side}"] = (
            f"{bone}_{suffix}", parent if parent in ("hips", "chest") else f"{parent}.{side}"
        )

RIG = bpy.data.objects["RIG-Spring"]
OUT = Path(__file__).resolve().parents[1] / "Content" / "ImportSource" / "Characters" / "Spring"
OUT.mkdir(parents=True, exist_ok=True)


def make_rig():
    armature = bpy.data.armatures.new("SpringSkeleton")
    rig = bpy.data.objects.new("SpringRig", armature)
    bpy.context.scene.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    root = armature.edit_bones.new("root")
    root.tail = (0, 0, .1)
    for name, (source, parent) in JOINTS.items():
        original = RIG.data.bones[source]
        bone = armature.edit_bones.new(name)
        bone.head, bone.tail = original.head_local, original.tail_local
        bone.align_roll(original.matrix_local.to_3x3().col[2])
        bone.parent = armature.edit_bones[parent]
    bpy.ops.object.mode_set(mode="OBJECT")
    return rig


def cage_group(name):
    """Collapse the film rig's twist and corrective influences to body joints."""
    side = name[-1:].lower()
    if side in ("l", "r") and name.endswith(("_L", "_R")):
        for prefix, joint in (
            ("thigh", "upperleg"), ("hip_fix", "upperleg"),
            ("shin", "lowerleg"), ("knee", "lowerleg"), ("foot", "foot"),
            ("toe", "toes"), ("clavi", "shoulder"), ("arm_", "upperarm"),
            ("forearm", "lowerarm"), ("hand", "hand"),
            ("jacket_sleeve", "upperarm"), ("sweater_sleeve", "upperarm"),
        ):
            if name.startswith(prefix):
                return f"{joint}.{side}"
    if name.startswith(("pelvis_def", "jacket_skirt")):
        return "hips"
    if name.startswith(("head_def", "neck_3_def")):
        return "head"
    if name.startswith(("spine_1", "spine_2")):
        return "spine"
    if name.startswith(("spine_3", "scarf_", "sweater_collar", "sweater_neck", "neck_")):
        return "chest"
    return None


def cage_weights(cage):
    mesh = cage.data
    mesh.calc_loop_triangles()
    points = [cage.matrix_world @ v.co for v in mesh.vertices]
    triangles = [tuple(tri.vertices) for tri in mesh.loop_triangles]
    tree = BVHTree.FromPolygons(points, triangles, all_triangles=True)
    weights = []
    for vertex in mesh.vertices:
        groups = defaultdict(float)
        for group in vertex.groups:
            joint = cage_group(cage.vertex_groups[group.group].name)
            if joint:
                groups[joint] += group.weight
        total = sum(groups.values())
        weights.append({k: v / total for k, v in groups.items()} if total else {})
    return tree, triangles, points, weights


def transfer(point, cage):
    tree, triangles, points, all_weights = cage
    hit, _, index, _ = tree.find_nearest(point)
    indices = triangles[index]
    a, b, c = (points[i] for i in indices)
    barycentric = geometry.barycentric_transform(
        hit, a, b, c, Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
    )
    weights = defaultdict(float)
    for index, factor in zip(indices, barycentric):
        for name, weight in all_weights[index].items():
            weights[name] += max(0, factor) * weight
    top = sorted(weights.items(), key=lambda entry: -entry[1])[:4]
    total = sum(weight for _, weight in top)
    return {name: weight / total for name, weight in top} if total else {"chest": 1.0}


CLOTHING = {
    "GEO-spring_jacket": "BlenRig_mdef_cage_jacket",
    "GEO-spring_pullover": "BlenRig_mdef_cage_sweater",
    "GEO_spring_arms": "BlenRig_mdef_cage",
    "GEO_spring_jacket_stitches": "BlenRig_mdef_cage_jacket",
    "GEO_spring_pants": "BlenRig_mdef_cage",
    "GEO_spring_pants_stitches": "BlenRig_mdef_cage",
    "GEO_spring_scarf": "BlenRig_mdef_cage_scarf",
    **{f"GEO_spring_boots{kind}.{s.lower()}": f"BlenRig_mdef_boot_{s}"
       for kind in ("", "_stitches") for s in ("L", "R")},
}
HEAD_PARTS = (
    "GEO-spring_head", "GEO_spring_eye.l", "GEO_spring_eye.r", "GEO_spring_eyebrows",
    "GEO_spring_eyelashes", "GEO_spring_hair_braided", "GEO_spring_hair_ears",
    "GEO_spring_hair_main", "GEO_spring_hair_ponytail", "GEO_spring_hairband_endpiece",
    "GEO_spring_hairband_main", "GEO_spring_gums_bottom", "GEO_spring_gums_top",
    "GEO_spring_teeth_bottom", "GEO_spring_teeth_top",
)
PALETTE = {
    "head": ((.58, .28, .19), "TEX_spring_head_color.png"),
    "hands": ((.58, .28, .19), "TEX_spring_hands_color"),
    "head.mouth_inside": ((.16, .038, .035), None),
    "hair": ((.075, .026, .012), None),
    "boots": ((.29, .125, .051), "fabric_leather_bright02_col_tileable"),
    "jacket": ((.20, .39, .22), "fabric-green-color"),
    "pullover": ((.66, .46, .23), None),
    "pants": ((.20, .135, .088), None),
    "scarf": ((.59, .085, .10), "fabric_cloth_red_col_tileable.png"),
    "scarf_ends": ((.59, .085, .10), None),
    "hairband": ((.45, .060, .078), None),
    "stitches": ((.70, .51, .31), None),
    "stitches_button": ((.70, .51, .31), None),
    "button": ((.22, .10, .052), None),
    "eyes_white": ((.83, .76, .66), None),
    "eyes_iris": ((.15, .21, .09), None),
    "eyes_pupil": ((.013, .009, .006), None),
    "gums": ((.40, .11, .09), None),
    "teeth": ((.81, .73, .56), None),
}


def material(original, cache):
    source = original.name.removeprefix("MAT_spring.").removesuffix("_hair")
    if source.startswith("jacket_hair"):
        source = "jacket"
    if original.name in ("OMAT_Hair_viewport", "MAT_spring_hair", "MAT_spring_hair_eyebrows", "MAT_spring_hair_eyelashes"):
        source = "hair"
    if source in cache:
        return cache[source]
    color, texture = PALETTE[source]
    mat = bpy.data.materials.new(f"Spring_{source.replace('.', '_')}")
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Roughness"].default_value = .75
    if texture:
        image = bpy.data.images.get(texture)
        if image and image.size[0]:
            width, height = image.size
            scale = min(1.0, 2048 / max(width, height))
            if scale < 1:
                image = image.copy()
                image.scale(round(width * scale), round(height * scale))
                image.pack()
            node = mat.node_tree.nodes.new("ShaderNodeTexImage")
            node.image = image
            mat.node_tree.links.new(node.outputs["Color"], shader.inputs["Base Color"])
    cache[source] = mat
    return mat


def assemble(rig):
    materials = {}
    parts = []
    cages = {name: cage_weights(bpy.data.objects[name]) for name in set(CLOTHING.values())}
    for name in (*CLOTHING, *HEAD_PARTS, "GEO_spring_pants_button"):
        original = bpy.data.objects[name]
        mesh = original.data.copy()
        mesh.transform(original.matrix_world)
        for i, mat in enumerate(mesh.materials):
            mesh.materials[i] = material(mat, materials)
        part = bpy.data.objects.new("SpringPart", mesh)
        bpy.context.scene.collection.objects.link(part)
        part.vertex_groups.clear()
        groups = {joint: part.vertex_groups.new(name=joint) for joint in JOINTS}
        for v in mesh.vertices:
            if name in CLOTHING:
                weights = transfer(v.co, cages[CLOTHING[name]])
            else:
                weights = {"hips" if name.endswith("pants_button") else "head": 1.0}
            for joint, weight in weights.items():
                groups[joint].add([v.index], weight, "REPLACE")
        parts.append(part)
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    mesh = parts[0]
    assert set(mesh.vertex_groups.keys()) == set(JOINTS), list(mesh.vertex_groups.keys())
    assert all(vertex.groups for vertex in mesh.data.vertices)
    mesh.name = "Spring"
    mesh.data.name = "Spring"
    mesh.parent = rig
    deform = mesh.modifiers.new("SpringSkin", "ARMATURE")
    deform.object = rig
    return mesh


def animate(rig, animation_path):
    bpy.context.scene.render.fps = 60
    bpy.context.scene.render.fps_base = 1
    before = set(bpy.data.objects)
    # Import only the eight clips used by the game. Buffer indices stay intact.
    glb = animation_path.read_bytes()
    json_size = struct.unpack_from("<I", glb, 12)[0]
    document = json.loads(glb[20:20 + json_size])
    document["animations"] = [clip for clip in document["animations"] if clip["name"] in CLIPS]
    encoded = json.dumps(document, separators=(",", ":")).encode("utf-8")
    encoded += b" " * (-len(encoded) % 4)
    binary = glb[20 + json_size:]
    with TemporaryDirectory() as folder:
        filtered = Path(folder) / "KayKitClips.glb"
        filtered.write_bytes(
            struct.pack("<4sIII4s", b"glTF", 2, len(encoded) + len(binary) + 20,
                        len(encoded), b"JSON") + encoded + binary
        )
        bpy.ops.import_scene.gltf(filepath=str(filtered))
    source = next(obj for obj in set(bpy.data.objects) - before if obj.type == "ARMATURE")
    actions = {track.name: track.strips[0].action for track in source.animation_data.nla_tracks}
    for track in source.animation_data.nla_tracks:
        track.mute = True
    armature = rig.animation_data_create()
    bpy.context.scene.render.fps = 30
    for name in CLIPS:
        print(f"Baking {name}", flush=True)
        source.animation_data.action = actions[name]
        action = bpy.data.actions.new(name)
        armature.action = action
        first, last = map(int, actions[name].frame_range)
        for frame in range(first, last + 1, 2):
            bpy.context.scene.frame_set(frame)
            rotations = {"root": rig.data.bones["root"].matrix_local.to_quaternion()}
            for joint in JOINTS:
                pose = rig.pose.bones[joint]
                target_rest = pose.bone.matrix_local.to_quaternion()
                parent_rest = pose.parent.bone.matrix_local.to_quaternion()
                parent_rot = rotations[pose.parent.name] @ parent_rest.inverted() @ target_rest
                if joint.startswith("shoulder"):
                    rotations[joint] = parent_rot
                    continue
                src = source.pose.bones[joint]
                rest = src.bone.matrix_local
                delta = src.matrix.to_quaternion() @ rest.to_quaternion().inverted()
                desired_rot = delta @ target_rest
                rotations[joint] = desired_rot
                pose.rotation_mode = "QUATERNION"
                pose.rotation_quaternion = parent_rot.inverted() @ desired_rot
                if joint == "hips":
                    pose.location = target_rest.inverted() @ (
                        (src.matrix.translation - rest.translation) * .012
                    )
                    pose.keyframe_insert(data_path="location", frame=frame / 2)
                pose.keyframe_insert(data_path="rotation_quaternion", frame=frame / 2)
        armature.action = None
        track = armature.nla_tracks.new()
        track.name = name
        track.strips.new(name, 0, action)
        track.mute = True
    for track in armature.nla_tracks:
        track.mute = False


def main():
    print("Preparing Spring skin", flush=True)
    bpy.context.window.scene = bpy.data.scenes.new("SpringExport")
    rig = make_rig()
    mesh = assemble(rig)
    print("Importing KayKit clips", flush=True)
    animate(rig, Path(sys.argv[sys.argv.index("--") + 1]))
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    print("Exporting Spring", flush=True)
    with TemporaryDirectory(dir=OUT) as folder:
        output = Path(folder) / "Spring.glb"
        bpy.ops.export_scene.gltf(
            filepath=str(output), use_active_scene=True, use_selection=True,
            export_morph=False, export_colors=False,
            export_animation_mode="NLA_TRACKS", export_frame_range=False,
        )
        with output.open("rb") as stream:
            stream.seek(12)
            size, tag = struct.unpack("<I4s", stream.read(8))
            assert tag == b"JSON"
            document = json.loads(stream.read(size))
        assert len(document["skins"]) == len(document["meshes"]) == 1
        assert {clip["name"] for clip in document["animations"]} == set(CLIPS)
        assert all({"JOINTS_0", "WEIGHTS_0"} <= part["attributes"].keys()
                   for part in document["meshes"][0]["primitives"])
        assert output.stat().st_size < 100_000_000, "Spring GLB exceeds 100 MB"
        output.replace(OUT / output.name)


if __name__ == "__main__":
    main()
