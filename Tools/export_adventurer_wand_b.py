"""Export the approved WandCast ThumbLoop B take from Blender 4.0.

Open the approved blend in background mode and run this script with
-- <original Adventurer.glb> <output directory>. A separate output directory
allows review before replacing the project's Adventurer.glb.
"""

import json
from pathlib import Path
import struct
import sys

import bpy
from mathutils import Matrix, Vector
import numpy as np


CLIP = "Spellcast_WandB"
MORPH = "WandGripRight"
FIRST, LAST, RELEASE, FPS = 1, 58, 44, 24
BLENDER_TO_UE = Matrix.Diagonal((1., -1., 1.))
GLTF_TO_UE = Matrix(((1., 0., 0.), (0., 0., 1.), (0., 1., 0.)))


class Glb:
    def __init__(self, path):
        data = path.read_bytes()
        magic, version, total, json_size, json_type = struct.unpack_from("<4sIII4s", data)
        binary_size, binary_type = struct.unpack_from("<I4s", data, 20 + json_size)
        if ((magic, version, json_type, binary_type) != (b"glTF", 2, b"JSON", b"BIN\0")
                or total != len(data) or len(data) != 28 + json_size + binary_size):
            raise ValueError(f"Expected a GLB 2.0 with one binary chunk: {path}")
        self.document = json.loads(data[20:20 + json_size])
        self.binary = bytearray(data[28 + json_size:])

    def array(self, index, width):
        accessor = self.document["accessors"][index]
        view = self.document["bufferViews"][accessor["bufferView"]]
        dtype = np.dtype({5121: "u1", 5123: "<u2", 5126: "<f4"}[accessor["componentType"]])
        return np.ndarray(
            (accessor["count"], width), dtype=dtype, buffer=self.binary,
            offset=view.get("byteOffset", 0) + accessor.get("byteOffset", 0),
            strides=(view.get("byteStride", width * dtype.itemsize), dtype.itemsize),
        )

    def append_delta(self, values):
        raw = values.astype("<f4").tobytes()
        views = self.document["bufferViews"]
        accessors = self.document["accessors"]
        views.append({"buffer": 0, "byteOffset": len(self.binary), "byteLength": len(raw)})
        self.binary.extend(raw)
        accessors.append({
            "bufferView": len(views) - 1, "componentType": 5126,
            "count": len(values), "type": "VEC3",
            "min": values.min(axis=0).tolist(), "max": values.max(axis=0).tolist(),
        })
        return len(accessors) - 1

    def write(self, path):
        self.document["buffers"][0]["byteLength"] = len(self.binary)
        data = json.dumps(self.document, separators=(",", ":")).encode("utf-8")
        data += b" " * (-len(data) % 4)
        temporary = path.with_suffix(".tmp")
        with temporary.open("wb") as stream:
            stream.write(struct.pack("<4sIII4s", b"glTF", 2, len(data) + len(self.binary) + 28,
                                     len(data), b"JSON"))
            stream.write(data)
            stream.write(struct.pack("<I4s", len(self.binary), b"BIN\0"))
            stream.write(self.binary)
        temporary.replace(path)


def blender_to_gltf(vectors):
    return vectors[:, (0, 2, 1)] * (1., 1., -1.)


def update_mesh(glb, mesh, joint_names):
    model, = glb.document["meshes"]
    primitive, = model["primitives"]
    attributes = primitive["attributes"]
    joints = glb.array(attributes["JOINTS_0"], 4)
    weights = glb.array(attributes["WEIGHTS_0"], 4)
    keys = mesh.data.shape_keys.key_blocks
    basis = np.empty((len(mesh.data.vertices), 3), dtype=np.float32)
    grip = np.empty_like(basis)
    keys["Basis"].data.foreach_get("co", basis.ravel())
    keys[MORPH].data.foreach_get("co", grip.ravel())
    np.testing.assert_allclose(blender_to_gltf(basis), glb.array(attributes["POSITION"], 3),
                               rtol=0., atol=3e-6)

    joint_number = {name: i for i, name in enumerate(joint_names)}
    group_to_joint = [joint_number[group.name] for group in mesh.vertex_groups]
    right_arm = {joint_number["hand.r"], joint_number["lowerarm.r"]}
    changed = 0
    for vertex, indices, values in zip(mesh.data.vertices, joints, weights, strict=True):
        original = {int(index): float(value) for index, value in zip(indices, values) if value > 0}
        approved = {group_to_joint[g.group]: g.weight for g in vertex.groups if g.weight > 0}
        differences = {i for i in original.keys() | approved.keys()
                       if abs(original.get(i, 0.) - approved.get(i, 0.)) > 1e-5}
        if not differences:
            continue
        if differences - right_arm or len(approved) > 4 or abs(sum(approved.values()) - 1.) > 1e-5:
            raise ValueError(f"Unexpected skin weights at vertex {vertex.index}")
        changed += 1
        indices.fill(0)
        values.fill(0)
        for slot, (index, value) in enumerate(sorted(approved.items(), key=lambda pair: -pair[1])):
            indices[slot], values[slot] = index, value

    displacement = blender_to_gltf(grip - basis)
    moving = np.linalg.norm(displacement, axis=1) > 1e-6
    if not np.any(moving):
        raise ValueError("The approved grip morph has no vertex displacement")
    names = model["extras"]["targetNames"]
    if names not in (["RelaxedHands"], ["RelaxedHands", MORPH]):
        raise ValueError(f"Unexpected morph targets: {names}")
    if names[-1] == MORPH:
        current = glb.array(primitive["targets"][-1]["POSITION"], 3)
        np.testing.assert_allclose(current, displacement, rtol=0., atol=1e-7)
    else:
        # Release the array views before resizing the GLB binary chunk.
        del joints, weights, indices, values
        normals = np.asarray(keys[MORPH].normals_vertex_get(), dtype=np.float32).reshape(-1, 3)
        basis_normals = np.asarray(keys["Basis"].normals_vertex_get(), dtype=np.float32).reshape(-1, 3)
        primitive["targets"].append({
            "POSITION": glb.append_delta(displacement),
            "NORMAL": glb.append_delta(blender_to_gltf(normals - basis_normals)),
        })
        names.append(MORPH)
        model["weights"].append(0.)
    print(f"WAND_MESH right-arm weight changes={changed}, morph vertices={int(moving.sum())}")


def measure_grip(glb, rig, hand_index):
    scene = bpy.context.scene
    hand = rig.pose.bones["hand.r"]
    grip = bpy.data.objects["Right-hand grip socket"]
    wand = bpy.data.objects["Summon wand grip"]
    skin, = glb.document["skins"]
    inverse_bind = glb.array(skin["inverseBindMatrices"], 16)[hand_index].reshape(4, 4).T
    bind = Matrix(inverse_bind.tolist()).inverted()
    ue_hand_rest = GLTF_TO_UE @ bind.to_quaternion().to_matrix() @ GLTF_TO_UE
    blender_hand_rest = (rig.matrix_world @ hand.bone.matrix_local).to_quaternion().to_matrix()
    hand_basis = ue_hand_rest.transposed() @ BLENDER_TO_UE @ blender_hand_rest

    locations, axes = [], []
    for frame in (FIRST, RELEASE, LAST):
        scene.frame_set(frame)
        hand_world = rig.matrix_world @ hand.matrix
        wand_from_hand = hand_world.inverted() @ grip.matrix_world
        wand_from_hand @= grip.matrix_world.inverted() @ wand.matrix_world
        location = hand_basis @ wand_from_hand.translation * 100.
        # Reflect the lateral axis of the wand frame to preserve its authored +Z.
        rotation = hand_basis @ wand_from_hand.to_quaternion().to_matrix() @ BLENDER_TO_UE
        quaternion = rotation.to_quaternion()
        locations.append(list(location))
        axes.append(list(rotation @ Vector((0., 0., 1.))))
        if frame == RELEASE:
            evidence = {
                "bone": "hand_r",
                "location_cm": list(location),
                "quaternion_xyzw": [quaternion.x, quaternion.y, quaternion.z, quaternion.w],
                "ue_hand_ref_location_cm": list(GLTF_TO_UE @ bind.translation * 100.),
                "ue_hand_ref_quaternion_xyzw": list(ue_hand_rest.to_quaternion())[1:]
                + [ue_hand_rest.to_quaternion().w],
                "release_frame": RELEASE,
                "release_grip_origin_cm": list(BLENDER_TO_UE @ wand.matrix_world.translation * 100.),
                "release_tip_axis": list(BLENDER_TO_UE @ wand.matrix_world.to_3x3().col[2]),
            }
    np.testing.assert_allclose(locations, [locations[1]] * 3, atol=5e-5)
    np.testing.assert_allclose(axes, [axes[1]] * 3, atol=5e-6)
    return evidence


def export_action(output, rig, joint_names):
    # Interchange discovers the animated skeleton through a skin. A triangle
    # per joint gives it the exact hierarchy without duplicating the character.
    vertices, faces = [], []
    for i in range(len(joint_names)):
        x = i * .01
        vertices.extend([(x, 0., 0.), (x + .003, 0., 0.), (x, .003, 0.)])
        faces.append((3 * i, 3 * i + 1, 3 * i + 2))
    geometry = bpy.data.meshes.new("WandBAnimationSkin")
    geometry.from_pydata(vertices, [], faces)
    carrier = bpy.data.objects.new(geometry.name, geometry)
    bpy.context.collection.objects.link(carrier)
    carrier.parent = rig
    carrier.modifiers.new("Armature", "ARMATURE").object = rig
    for i, name in enumerate(joint_names):
        carrier.vertex_groups.new(name=name).add(list(faces[i]), 1., "REPLACE")

    scene = bpy.context.scene
    scene.frame_start, scene.frame_end = FIRST, LAST
    bpy.ops.object.select_all(action="DESELECT")
    carrier.select_set(True)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.gltf(
        filepath=str(output), use_selection=True, export_materials="NONE",
        export_morph=False, export_frame_range=True, export_force_sampling=True,
        export_animation_mode="SCENE", export_optimize_animation_size=False,
    )
    glb = Glb(output)
    animation, = glb.document["animations"]
    animation["name"] = CLIP
    for index in {sampler["input"] for sampler in animation["samplers"]}:
        times = glb.array(index, 1).ravel()
        expected = np.arange(LAST - FIRST + 1) / FPS
        np.testing.assert_allclose(times - times[0], expected, atol=3e-7)
        times[:] = expected
        glb.document["accessors"][index].update(min=[0.], max=[float(expected[-1])])
    glb.write(output)


def main():
    source, output = map(Path, sys.argv[sys.argv.index("--") + 1:])
    output.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    rig = bpy.data.objects["AdventurerRig"]
    mesh = bpy.data.objects["Adventurer"]
    if (scene.render.fps / scene.render.fps_base != FPS or rig.animation_data.action.name != "B"
            or tuple(rig.animation_data.action.frame_range) != (1., 65.)):
        raise ValueError("Expected the approved 24 fps ThumbLoop B take")

    glb = Glb(source)
    skin, = glb.document["skins"]
    joints = [glb.document["nodes"][n]["name"] for n in skin["joints"]]
    update_mesh(glb, mesh, joints)
    evidence = measure_grip(glb, rig, joints.index("hand.r"))
    export_action(output / f"{CLIP}.glb", rig, joints)
    glb.write(output / source.name)
    (output / f"{CLIP}.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
