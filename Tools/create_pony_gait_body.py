"""Add the existing four-leg gait skin to each split pony body using Python 3."""

import json
import struct
from itertools import chain
from pathlib import Path


SOURCE = Path(__file__).resolve().parents[1] / "Content/ImportSource/Ponies"
COLORS = ("Blue", "Brown", "Pink", "Red", "Yellow", "Mint")
MATERIALS = ("Coat", "Saddle", "Trim", "Hoof", "Mane")
# glTF coordinates in metres (X, up, forward). Unreal swaps the last two axes.
PIVOTS = {
    "leg_front_left": (0.23, 0.50, 0.30),
    "leg_front_right": (-0.23, 0.50, 0.30),
    "leg_hind_left": (0.23, 0.50, -0.38),
    "leg_hind_right": (-0.23, 0.50, -0.38),
}
IDENTITY = (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read_glb(path):
    raw = path.read_bytes()
    magic, version, length, json_length, json_type = struct.unpack_from("<4s4I", raw)
    require((magic, version, length, json_type) == (b"glTF", 2, len(raw), 0x4E4F534A),
            f"Invalid GLB 2.0 file: {path}")
    bin_offset = 20 + json_length
    bin_length, bin_type = struct.unpack_from("<2I", raw, bin_offset)
    require(bin_type == 0x004E4942 and bin_offset + 8 + bin_length == length,
            f"Invalid embedded buffer: {path}")
    return json.loads(raw[20:bin_offset]), bytearray(raw[bin_offset + 8:])


def write_glb(path, document, data):
    metadata = json.dumps(document, separators=(",", ":")).encode("utf-8")
    metadata += b" " * (-len(metadata) % 4)
    header = struct.pack("<4s4I", b"glTF", 2, 28 + len(metadata) + len(data),
                         len(metadata), 0x4E4F534A)
    path.write_bytes(header + metadata + struct.pack("<2I", len(data), 0x004E4942) + data)


def accessor_values(document, data, index, kind, formats):
    accessor = document["accessors"][index]
    view = document["bufferViews"][accessor["bufferView"]]
    require(accessor["type"] == kind and accessor["componentType"] in formats
            and "sparse" not in accessor and view["buffer"] == 0, f"Unexpected accessor {index}")
    element = struct.Struct("<" + formats[accessor["componentType"]])
    offset = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    stride = view.get("byteStride", element.size)
    return [element.unpack_from(data, offset + i * stride) for i in range(accessor["count"])]


def append_accessor(document, data, rows, kind, component_type, fmt, target=None):
    data.extend(b"\0" * (-len(data) % 4))
    offset = len(data)
    pack = struct.Struct("<" + fmt).pack
    for row in rows:
        data.extend(pack(*row))
    view = {"buffer": 0, "byteOffset": offset, "byteLength": len(data) - offset}
    if target is not None:
        view["target"] = target
    view_index = len(document["bufferViews"])
    document["bufferViews"].append(view)
    accessor_index = len(document["accessors"])
    document["accessors"].append({"bufferView": view_index, "componentType": component_type,
                                  "count": len(rows), "type": kind})
    return accessor_index


def connected_components(positions, indices):
    # Weld only for finding shells. Exported normal and UV seams stay intact.
    neighbors = [set() for _ in positions]
    by_position = {}
    for index, position in enumerate(positions):
        key = tuple(round(axis, 6) for axis in position)
        first = by_position.setdefault(key, index)
        neighbors[index].add(first)
        neighbors[first].add(index)
    for a, b, c in zip(indices[::3], indices[1::3], indices[2::3]):
        neighbors[a].update((b, c))
        neighbors[b].add(a)
        neighbors[c].add(a)

    seen = set()
    for index in range(len(positions)):
        if index in seen:
            continue
        component = [index]
        seen.add(index)
        for vertex in component:
            new = neighbors[vertex] - seen
            seen.update(new)
            component.extend(new)
        yield component


def weight_for_height(height):
    # Let the whole hoof and the lower leg move together. Smoothstep keeps the
    # weight gradient flat at both ends of the blend into the torso.
    t = min(1.0, max(0.0, (height - 0.28) / (0.55 - 0.28)))
    return 1.0 - t * t * (3.0 - 2.0 * t)


def skin_primitive(document, data, primitive, material, positions, indices):
    joints = [(0, 0, 0, 0)] * len(positions)
    weights = [(1.0, 0.0, 0.0, 0.0)] * len(positions)
    assigned = set()
    if material in ("Coat", "Hoof"):
        for component in connected_components(positions, indices):
            if material == "Coat" and min(positions[i][1] for i in component) > 0.20:
                continue
            points = [positions[i] for i in component]
            center = [(min(axis) + max(axis)) / 2 for axis in zip(*points)]
            joint, pivot = min(enumerate(PIVOTS.values(), 1),
                               key=lambda entry: sum((center[i] - entry[1][i]) ** 2 for i in (0, 2)))
            require(joint not in assigned and abs(center[0] - pivot[0]) < 0.02
                    and abs(center[2] - pivot[2]) < 0.05,
                    f"Unexpected {material} shell at {center}")
            assigned.add(joint)
            for index in component:
                weight = 1.0 if material == "Hoof" else weight_for_height(positions[index][1])
                if weight > 0:
                    joints[index] = (joint, 0, 0, 0)
                    weights[index] = (weight, 1.0 - weight, 0.0, 0.0)
        require(assigned == {1, 2, 3, 4}, f"Expected four weighted {material} shells, got {assigned}")

    attributes = primitive["attributes"]
    attributes["JOINTS_0"] = append_accessor(document, data, joints, "VEC4", 5121, "4B", 34962)
    attributes["WEIGHTS_0"] = append_accessor(document, data, weights, "VEC4", 5126, "4f", 34962)


def skin_body(color):
    source_name = f"Pony_{color}_Body"
    name = f"SK_PonyGaitBody_{color}"
    document, data = read_glb(SOURCE / f"{source_name}.glb")
    require(document["nodes"] == [{"mesh": 0, "name": source_name}]
            and len(document["meshes"]) == 1 and len(document["buffers"]) == 1
            and 0 <= len(data) - document["buffers"][0]["byteLength"] < 4,
            "Expected an untransformed pony body with one embedded mesh")
    prefix = f"Pony_{color}_"
    names = [mat["name"] for mat in document["materials"]]
    require(len(names) == len(MATERIALS) and set(names) == {prefix + part for part in MATERIALS},
            f"Unexpected material slots: {names}")

    primitives = document["meshes"][0]["primitives"]
    require([part["material"] for part in primitives] == list(range(len(MATERIALS))),
            "Expected one triangle primitive per slot")
    point_sets = []
    triangles = 0
    for primitive in primitives:
        material = names[primitive["material"]][len(prefix):]
        positions = accessor_values(document, data, primitive["attributes"]["POSITION"], "VEC3", {5126: "3f"})
        indices = [row[0] for row in accessor_values(
            document, data, primitive["indices"], "SCALAR", {5123: "H", 5125: "I"})]
        require(primitive.get("mode", 4) == 4 and len(indices) % 3 == 0, "Expected triangle indices")
        skin_primitive(document, data, primitive, material, positions, indices)
        point_sets.append(positions)
        triangles += len(indices) // 3

    document["meshes"][0]["name"] = name
    document["nodes"][0] = {"mesh": 0, "skin": 0, "name": name}
    document["nodes"].append({"name": "Root", "children": [2, 3, 4, 5]})
    document["nodes"].extend({"name": name, "translation": pivot} for name, pivot in PIVOTS.items())
    document["scenes"][document["scene"]]["nodes"] = [0, 1]
    inverse_bind = [(*IDENTITY, 0, 0, 0, 1)]
    inverse_bind.extend((*IDENTITY, -x, -y, -z, 1) for x, y, z in PIVOTS.values())
    matrices = append_accessor(document, data, inverse_bind, "MAT4", 5126, "16f")
    document["skins"] = [{"skeleton": 1, "joints": [1, 2, 3, 4, 5], "inverseBindMatrices": matrices}]
    document["buffers"][0]["byteLength"] = len(data)

    # Check the stored float32 values before writing the asset.
    weights = [row for primitive in primitives for row in accessor_values(
        document, data, primitive["attributes"]["WEIGHTS_0"], "VEC4", {5126: "4f"})]
    max_error = max(abs(sum(row) - 1.0) for row in weights)
    require(max_error < 1e-7 and min(chain.from_iterable(weights)) >= 0.0, "Invalid skin weights")
    target = SOURCE / f"{name}.glb"
    write_glb(target, document, data)
    axes = tuple(zip(*chain.from_iterable(point_sets)))
    bounds = [(round(100 * min(axes[i]), 6), round(100 * max(axes[i]), 6)) for i in (0, 2, 1)]
    print(f"{target.name}: {len(weights)} vertices, {triangles} triangles, UE XYZ bounds (cm) {bounds}")
    print(f"Root -> {', '.join(PIVOTS)}; max weight sum error {max_error:.2g}")


if __name__ == "__main__":
    for color in COLORS:
        skin_body(color)
