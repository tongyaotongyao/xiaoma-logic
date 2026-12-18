"""Add a gait-only hand shape to the skinned Adventurer GLB without rebaking it."""
import argparse
import json
from pathlib import Path
import struct

import numpy as np


MORPH = "RelaxedHands"
TYPES = {5121: "u1", 5123: "<u2", 5126: "<f4"}
WIDTHS = {"VEC3": 3, "VEC4": 4, "MAT4": 16}


def smooth(value, low, high):
    t = np.clip((value - low) / (high - low), 0., 1.)
    return t * t * (3. - 2. * t)


def add_hand_shape(source, output):
    with source.open("rb") as stream:
        magic, version, _ = struct.unpack("<4sII", stream.read(12))
        json_length, json_type = struct.unpack("<I4s", stream.read(8))
        assert (magic, version, json_type) == (b"glTF", 2, b"JSON")
        document = json.loads(stream.read(json_length))
        binary_length, binary_type = struct.unpack("<I4s", stream.read(8))
        assert binary_type == b"BIN\0"
        binary = bytearray(stream.read(binary_length))

    def read(index):
        accessor = document["accessors"][index]
        view = document["bufferViews"][accessor["bufferView"]]
        dtype = np.dtype(TYPES[accessor["componentType"]])
        width = WIDTHS[accessor["type"]]
        return np.ndarray((accessor["count"], width), dtype, buffer=binary,
                          offset=view.get("byteOffset", 0) + accessor.get("byteOffset", 0),
                          strides=(view.get("byteStride", width * dtype.itemsize), dtype.itemsize)).copy()

    def append(delta, include_bounds=False):
        assert len(binary) % 4 == 0
        data = delta.astype("<f4").tobytes()
        view = len(document["bufferViews"])
        document["bufferViews"].append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(data)})
        binary.extend(data)
        accessor = {"bufferView": view, "componentType": 5126, "count": len(delta), "type": "VEC3"}
        if include_bounds:
            accessor.update(min=delta.min(axis=0).tolist(), max=delta.max(axis=0).tolist())
        document["accessors"].append(accessor)
        return len(document["accessors"]) - 1

    assert len(document["meshes"]) == len(document["skins"]) == 1
    mesh = document["meshes"][0]
    names = mesh.setdefault("extras", {}).setdefault("targetNames", [])
    assert not names or names == [MORPH], names
    if names == [MORPH]:
        raise ValueError("Supply the original skinned asset without RelaxedHands")
    names.append(MORPH)
    mesh["weights"] = [0.]
    skin = document["skins"][0]
    joints_by_name = {document["nodes"][node]["name"]: i for i, node in enumerate(skin["joints"])}
    bind_matrices = read(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)

    for part in mesh["primitives"]:
        assert "targets" not in part
        attributes = part["attributes"]
        positions = read(attributes["POSITION"])
        normals = read(attributes["NORMAL"])
        skin_joints = read(attributes["JOINTS_0"])
        skin_weights = read(attributes["WEIGHTS_0"])
        displacement = np.zeros_like(positions)
        normal_delta = np.zeros_like(normals)
        for side, sign in (("l", 1.), ("r", -1.)):
            joint = joints_by_name[f"hand.{side}"]
            inverse_bind = bind_matrices[joint]
            rotation = inverse_bind[:3, :3]
            influences = (skin_weights * (skin_joints == joint)).sum(axis=1)
            selected = influences > .55
            local = positions[selected] @ rotation.T + inverse_bind[:3, 3]
            x, y, z = local.T
            finger_length = np.maximum(0., y - .027)
            blend = smooth(influences[selected], .55, .94)
            thumb = smooth(sign * x, .025, .041)
            radius = .044 + .036 * thumb
            angle = finger_length / radius
            bend = smooth(finger_length, 0., .033)
            # Bend the distal surface inward and close the splay without moving the palm or wrist.
            cosine, sine = np.cos(angle), np.sin(angle)
            curled = np.column_stack((
                x * (1. - .21 * bend) - sign * .007 * thumb * bend,
                y + radius * sine - finger_length - z * sine,
                radius * (1. - cosine) + z * cosine,
            ))
            difference = (curled - local) @ np.linalg.inv(rotation.T)
            displacement[selected] = difference * blend[:, None]
            nx, ny, nz = (normals[selected] @ rotation.T).T
            rotated = np.column_stack((nx, ny * cosine - nz * sine, ny * sine + nz * cosine))
            normal_delta[selected] = (rotated @ np.linalg.inv(rotation.T) - normals[selected]) * blend[:, None]
            distances = np.linalg.norm(displacement[selected], axis=1)
            assert .009 < distances.max() < .024 and (distances > .001).sum() > 150
            print(f"{side}: {(distances > .001).sum()} hand vertices moved; peak {distances.max()*100:.2f} cm")
        part["targets"] = [{"POSITION": append(displacement, include_bounds=True),
                            "NORMAL": append(normal_delta)}]

    document["buffers"][0]["byteLength"] = len(binary)
    data = json.dumps(document, separators=(",", ":")).encode("utf-8")
    data += b" " * (-len(data) % 4)
    temporary = output.with_suffix(".tmp")
    with temporary.open("wb") as stream:
        stream.write(struct.pack("<4sIII4s", b"glTF", 2, len(data) + len(binary) + 28, len(data), b"JSON"))
        stream.write(data)
        stream.write(struct.pack("<I4s", len(binary), b"BIN\0"))
        stream.write(binary)
    temporary.replace(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Original skinned Adventurer GLB")
    parser.add_argument("output", type=Path, help="Adventurer GLB containing RelaxedHands")
    args = parser.parse_args()
    add_hand_shape(args.source, args.output)
