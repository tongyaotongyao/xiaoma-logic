import json
import struct

import numpy as np


def sleeve_boundary(height, depth):
    # Width of the gap between the forearm and the right pouch as seen in
    # cross sections of the neutral Adventurer mesh.
    widths = np.interp(height, [.39, .44, .46, .48, .50, .52, .54, .56, .57, .58, .59],
                       [.184, .185, .187, .182, .171, .164, .155, .143, .132, .117, .109])
    return widths + .55 * np.maximum(0., abs(depth - .117) - .022)


def triangulate_boundary(loop):
    """Triangulate the opening projected onto its height/depth plane."""
    planar = loop[:, 1:]
    scale = 100.0
    u = planar * scale
    v = np.roll(u, -1, axis=0)
    orientation = np.sign(np.sum(u[:, 0] * v[:, 1] - u[:, 1] * v[:, 0]))
    available = np.arange(len(loop))
    result = []
    while len(available) > 3:
        current = u[available]
        prev = np.roll(current, 1, axis=0)
        follow = np.roll(current, -1, axis=0)

        def cross(a, b):
            return a[..., 0] * b[..., 1] - a[..., 1] * b[..., 0]

        area = cross(current - prev, follow - prev) * orientation
        found = False
        # Prefer well-proportioned ears so the closure has fewer long fan edges.
        sides_squared = (np.sum((current - prev)**2, axis=1)
                         + np.sum((follow - current)**2, axis=1)
                         + np.sum((prev - follow)**2, axis=1))
        for corner in np.argsort(-area / sides_squared):
            if area[corner] <= 1e-10:
                continue
            a, b, c = prev[corner], current[corner], follow[corner]
            contains = ((cross(b - a, current - a) * orientation >= -1e-9)
                        & (cross(c - b, current - b) * orientation >= -1e-9)
                        & (cross(a - c, current - c) * orientation >= -1e-9))
            contains[(np.array([corner - 1, corner, (corner + 1) % len(available)]))] = False
            if not contains.any():
                result.append(available[[corner - 1, corner, (corner + 1) % len(available)]])
                available = np.delete(available, corner)
                found = True
                break
        if not found:
            raise ValueError("The sleeve opening does not project to a simple polygon")
    result.append(available)
    return np.array(result)


def cut_right_sleeve(attributes, faces):
    rest = attributes["POSITION"]
    x, height, depth = rest.T
    boundary = -x - sleeve_boundary(height, depth)
    arm = boundary > 0.
    crossed = (arm[faces].sum(1) > 0) & (arm[faces].sum(1) < 3)
    region = ((x[faces] < -.09).all(1) & (height[faces].mean(1) > .46)
              & (height[faces].mean(1) < .586) & (depth[faces].mean(1) > .07)
              & (depth[faces].mean(1) < .155))
    cut_faces = crossed & region
    sliced = faces[cut_faces]

    _, welded = np.unique(np.round(rest, 5), axis=0, return_inverse=True)
    extras = {key: [] for key in attributes if key not in {"JOINTS_0", "WEIGHTS_0"}}
    added_faces = []
    intersections = {}
    ends = {}
    links = {}
    original_count = len(rest)

    def add_vertex(a, b, fraction):
        new = original_count + len(extras["POSITION"])
        for key, rows in extras.items():
            rows.append(attributes[key][a] * (1. - fraction) + attributes[key][b] * fraction)
        return new

    def intersect(a, b, sleeve_side):
        edge = tuple(sorted((a, b)))
        key = (*edge, sleeve_side)
        if key not in intersections:
            t = float(boundary[a] / (boundary[a] - boundary[b]))
            intersections[key] = add_vertex(a, b, t)
        return intersections[key]

    for triangle in sliced:
        topology_keys = []
        for sleeve_side in (True, False):
            polygon = []
            for a, b in zip(triangle, np.roll(triangle, -1)):
                if arm[a] == sleeve_side:
                    polygon.append(a)
                if arm[a] != arm[b]:
                    vertex = intersect(a, b, sleeve_side)
                    polygon.append(vertex)
                    key = tuple(sorted((welded[a], welded[b])))
                    ends.setdefault(key, {})[sleeve_side] = vertex
                    if sleeve_side:
                        topology_keys.append(key)
            added_faces.extend([polygon[0], polygon[i], polygon[i + 1]]
                               for i in range(1, len(polygon) - 1))
        a, b = topology_keys
        links.setdefault(a, set()).add(b)
        links.setdefault(b, set()).add(a)

    tips = [key for key, adjacent in links.items() if len(adjacent) == 1]
    if len(tips) != 2 or any(len(nodes) > 2 for nodes in links.values()):
        raise ValueError(f"Expected an open sleeve seam, found {len(tips)} endpoints")
    path = [tips[0]]
    previous = None
    while path[-1] != tips[1]:
        further, = links[path[-1]] - {previous}
        previous = path[-1]
        path.append(further)
    if len(path) != len(links):
        raise ValueError("The sleeve seam contains a disconnected section")

    # Split the neighboring original face at each tip of the slit so no face
    # crosses a T-junction when the bag and sleeve move apart.
    for a, b in tips:
        candidates = np.flatnonzero((welded[faces] == a).any(1) & (welded[faces] == b).any(1) & ~cut_faces)
        if len(candidates) != 1:
            raise ValueError("Expected a single uncut face at each sleeve seam tip")
        face_index, = candidates
        face = faces[face_index]
        for i in range(3):
            u, v, opposite = np.roll(face, -i)
            if {welded[u], welded[v]} == {a, b}:
                tip = intersect(u, v, True)
                added_faces.extend(([u, tip, opposite], [tip, v, opposite]))
                cut_faces[face_index] = True
                break

    positions = np.array(extras["POSITION"])
    cap = triangulate_boundary(positions[[ends[key][True] - original_count for key in path]])
    cap_vertices = {}
    open_surface_face_count = len(added_faces) + int((~cut_faces).sum())
    for sleeve_side in (True, False):
        cap_outline = []
        for key in path:
            edge_index = ends[key][sleeve_side] - original_count
            cap_vertex = original_count + len(extras["POSITION"])
            for attr, rows in extras.items():
                value = rows[edge_index].copy()
                if attr == "TEXCOORD_0":
                    # Reuse continuous patches of the existing atlas. The seam
                    # touches several atlas islands which cannot be interpolated
                    # across the new interior faces.
                    center = np.array((.285, .900) if sleeve_side else (.102, .407))
                    sample = positions[edge_index, 1:] - (.547, .114)
                    value[:] = center + .035 * sample
                if attr == "NORMAL":
                    value[:] = (1. if sleeve_side else -1., 0., 0.)
                rows.append(value)
            cap_outline.append(cap_vertex)
        caps = np.array(cap_outline)[cap]
        xyz = np.array(extras["POSITION"])[caps[0] - original_count]
        if (np.cross(xyz[1] - xyz[0], xyz[2] - xyz[0])[0] > 0.) != sleeve_side:
            caps = caps[:, ::-1]
        added_faces.extend(caps)
        cap_vertices[sleeve_side] = np.array(cap_outline)

    new_positions = np.array(extras["POSITION"])
    data = {key: np.concatenate((attributes[key], new_values)).astype(attributes[key].dtype)
            for key, new_values in extras.items()}
    normals = data["NORMAL"][original_count:]
    normals /= np.linalg.norm(normals, axis=1, keepdims=True)
    for attr in ("JOINTS_0", "WEIGHTS_0"):
        data[attr] = np.pad(attributes[attr], ((0, len(new_positions)), (0, 0)))
    data["WEIGHTS_0"][original_count:, 0] = 1.
    sided_cut = {
        sleeve_side: np.unique([index for key, index in intersections.items() if key[2] == sleeve_side]
                         + list(cap_vertices[sleeve_side])) for sleeve_side in (True, False)
    }
    tip_positions = np.array([positions[ends[key][True] - original_count] for key in tips])
    print(f"Separated {len(sliced)} original faces along {len(path)} connected sleeve edges")
    return data, np.concatenate((faces[~cut_faces], added_faces)), sided_cut, tip_positions, open_surface_face_count


def save_arrays(doc, binary, views, output):
    final = bytearray(binary)
    for accessor_index, data in views.items():
        data = np.ascontiguousarray(data)
        pad = -len(final) % 4
        final.extend(b"\0" * pad)
        index = len(doc["bufferViews"])
        doc["bufferViews"].append({"buffer": 0, "byteOffset": len(final), "byteLength": data.nbytes})
        final.extend(data.tobytes())
        accessor = doc["accessors"][accessor_index]
        accessor["bufferView"] = index
        accessor["count"] = len(data)
        accessor.pop("byteOffset", None)
        if "min" in accessor:
            accessor["min"] = data.min(axis=0).reshape(-1).tolist()
        if "max" in accessor:
            accessor["max"] = data.max(axis=0).reshape(-1).tolist()
    final.extend(b"\0" * (-len(final) % 4))
    doc["buffers"][0]["byteLength"] = len(final)
    header = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    header += b" " * (-len(header) % 4)
    temporary = output.with_suffix(".tmp")
    with temporary.open("wb") as stream:
        stream.write(struct.pack("<4sIII4s", b"glTF", 2, 28+len(header)+len(final), len(header), b"JSON"))
        stream.write(header)
        stream.write(struct.pack("<I4s", len(final), b"BIN\0"))
        stream.write(final)
    temporary.replace(output)
