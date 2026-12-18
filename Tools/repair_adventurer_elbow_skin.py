"""Repair the Adventurer's shoulder, sleeve and elbow weights in a copy of the GLB."""
import argparse
import json
from pathlib import Path
import struct

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra
from adventurer_sleeve_geometry import cut_right_sleeve, save_arrays


def read_mesh(path):
    blob = bytearray(path.read_bytes())
    magic, version, size, json_size, json_kind = struct.unpack_from("<4sIII4s", blob)
    if (magic, version, size, json_kind) != (b"glTF", 2, len(blob), b"JSON"):
        raise ValueError("Expected a glTF 2 binary file")
    document = json.loads(blob[20:20 + json_size])
    binary_size, binary_kind = struct.unpack_from("<I4s", blob, 20 + json_size)
    binary = memoryview(blob)[28 + json_size:]
    if binary_kind != b"BIN\0" or binary_size != len(binary):
        raise ValueError("Expected a single GLB binary chunk")

    def accessor(index):
        info = document["accessors"][index]
        view = document["bufferViews"][info["bufferView"]]
        dtype = np.dtype({5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}[info["componentType"]])
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[info["type"]]
        return np.ndarray(
            (info["count"], width), dtype, buffer=binary,
            offset=view.get("byteOffset", 0) + info.get("byteOffset", 0),
            strides=(view.get("byteStride", width * dtype.itemsize), dtype.itemsize),
        )

    if len(document["meshes"]) != 1 or len(document["skins"]) != 1:
        raise ValueError("Expected the Adventurer mesh and its skin")
    primitive, = document["meshes"][0]["primitives"]
    names = [document["nodes"][node]["name"] for node in document["skins"][0]["joints"]]
    attributes = primitive["attributes"]
    inverse_bind = accessor(document["skins"][0]["inverseBindMatrices"]).reshape(-1, 4, 4)
    bind = np.linalg.inv(inverse_bind.transpose(0, 2, 1))[:, :3, 3]
    targets, = primitive["targets"]
    accessors = dict(attributes)
    accessors.update({f"MORPH_{key}": value for key, value in targets.items()})
    arrays = {key: accessor(index) for key, index in accessors.items()}
    return (document, binary, accessors, primitive["indices"], arrays,
            accessor(primitive["indices"]).reshape(-1, 3), names, bind)

def smooth(value, lo, hi):
    ratio = np.clip((value - lo) / (hi - lo), 0., 1.)
    return ratio * ratio * (3. - 2. * ratio)


def surface_graph(points, triangles, seam_vertices, tips):
    # Weld UV/normal splits for weight calculation only. The GLB keeps the original
    # vertex and index streams. This also gives both sides of a seam identical weights.
    sides = np.zeros(len(points))
    for arm_side, sign in ((True, 1), (False, -1)):
        vertices = seam_vertices[arm_side]
        side = np.linalg.norm(points[vertices, None] - tips[None, :], axis=2).min(1) > .0001
        sides[vertices[side]] = sign
    records, group = np.unique(np.column_stack((np.round(points, 5), sides)),
                               axis=0, return_inverse=True)
    welded = records[:, :3]
    triangles = group[triangles]
    edges = np.unique(np.sort(np.concatenate((
        triangles[:, [0, 1]], triangles[:, [1, 2]], triangles[:, [2, 0]],
    )), axis=1), axis=0)
    edges = edges[edges[:, 0] != edges[:, 1]]
    length = np.linalg.norm(welded[edges[:, 0]] - welded[edges[:, 1]], axis=1)
    graph = coo_matrix((length, edges.T), shape=(len(welded), len(welded))).tocsr()
    return welded, group, graph


def repair(source, output):
    if output.resolve() == source.resolve():
        raise ValueError("Use a separate output GLB")
    doc, binary, accessors, index_accessor, arrays, triangles, names, bind = read_mesh(source)
    original_count = len(arrays["POSITION"])
    arrays, triangles, seam_vertices, tips, open_surface = cut_right_sleeve(arrays, triangles)
    rest, joints, weights = (arrays[key] for key in ("POSITION", "JOINTS_0", "WEIGHTS_0"))
    x, height, depth = rest.T
    width = np.abs(x)
    target = np.zeros((len(rest), len(names)), dtype=np.float32)
    bone = {name: index for index, name in enumerate(names)}
    remaining_body = np.ones(len(rest))
    surface, group, graph = surface_graph(rest, triangles[:open_surface], seam_vertices, tips)
    pouch_distance = dijkstra(graph, directed=False, indices=np.unique(group[seam_vertices[False]]),
                              min_only=True)[group]
    pouch_protection = .68 + .32 * smooth(pouch_distance, .002, .078)
    branch_mask = np.zeros(len(rest))
    preserve_palm = np.zeros(len(rest))
    for side, sign in (("l", 1), ("r", -1)):
        on_side = x * sign > 0.
        clavicle, shoulder, elbow, wrist = [
            bone[name + "." + side] for name in ("shoulder", "upperarm", "lowerarm", "hand")
        ]
        segment = bind[wrist] - bind[shoulder]
        axis = segment / np.linalg.norm(segment)
        along = (rest - bind[shoulder]) @ axis
        elbow_at = (bind[elbow] - bind[shoulder]) @ axis
        wrist_at = np.linalg.norm(segment)

        sx, sh, sz = surface.T
        seed = (sx * sign > .185) & (sh < .556) & (sh > .399) & (sz > .070) & (sz < .155)
        distance = dijkstra(graph, directed=False, indices=np.flatnonzero(seed), min_only=True)
        arm = (1. - smooth(distance[group], .025, .158)) * on_side
        if side == "r":
            arm *= pouch_protection
        lower_arm_mask = (1. - smooth(distance[group], .008, .04)) * on_side
        forearm = smooth(along, elbow_at - .047, elbow_at + .053)
        hand = smooth(along, wrist_at - .020, wrist_at + .024)
        collar = ((1. - arm) * smooth(width, .048, .122) * smooth(height, .576, .635)
                  * (1. - smooth(height, .675, .717)) * (1. - smooth(abs(depth - .112), .040, .088))
                  * on_side * .8)
        remaining_body -= arm + collar
        target[:, clavicle] = collar
        target[:, shoulder] = arm * (1. - forearm)
        target[:, elbow] = arm * forearm * (1. - hand)
        target[:, wrist] = arm * forearm * hand
        branch_mask += lower_arm_mask * smooth(height, .38, .401) * (1. - smooth(height, .575, .61))
        preserve_palm += lower_arm_mask * smooth(along, wrist_at + .009, wrist_at + .025)

    hips = 1. - smooth(height, .450, .540)
    chest = smooth(height, .535, .625)
    head = smooth(height, .662, .724)
    target[:, bone["hips"]] = remaining_body * hips
    target[:, bone["spine"]] = remaining_body * (1. - hips) * (1. - chest)
    target[:, bone["chest"]] = remaining_body * (1. - hips) * chest * (1. - head)
    target[:, bone["head"]] = remaining_body * (1. - hips) * chest * head

    body_band = smooth(height, .404, .491) * (1. - smooth(height, .692, .725))
    bag_band = (smooth(width, .111, .146) * smooth(height, .397, .426)
                * (1. - smooth(height, .497, .538)))
    selection = np.maximum.reduce((body_band, branch_mask, bag_band)) * (1. - preserve_palm)
    selection[original_count:] = 1.
    changed = selection > 1e-6
    mix = selection[changed, None]
    new = target[changed] * mix
    np.add.at(new, (np.arange(len(new))[:, None], joints[changed]), weights[changed] * (1. - mix))
    top = np.argsort(-new, axis=1, kind="stable")[:, :4]
    values = np.take_along_axis(new, top, axis=1)
    print("Reweighted", len(top), "vertices, max discarded influence", 1. - values.sum(1).min())
    joints[changed] = top
    weights[changed] = values / values.sum(axis=1, keepdims=True)
    if not np.allclose(weights.sum(axis=1), 1., atol=1e-6) or not np.all(weights >= 0.):
        raise ValueError("Invalid skin weights")
    views = {index: arrays[key] for key, index in accessors.items()}
    views[index_accessor] = triangles.astype("<u4").reshape(-1, 1)
    save_arrays(doc, binary, views, output)

if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("source", type=Path)
    cli.add_argument("output", type=Path)
    args = cli.parse_args()
    repair(args.source, args.output)
