"""Build the soft icing cake tile as a single game mesh and mask atlas.

Run with Blender 4.0 in background mode:
    blender -b --factory-startup --python-exit-code 1 --python Tools/create_overflow_cake_tile.py

The sponge profile and six decorations are adapted from
Saved/CakeTileStudy/render_cake_tile_dripping.py. This file is self-contained
because the study and its renders live in the ignored Saved directory.
"""
from math import cos, exp, hypot, pi, sin, tau
from pathlib import Path
import struct
import zlib

import bpy
import numpy as np


SOURCE = Path(__file__).resolve().parents[1] / "Content" / "ImportSource" / "Board"
NAME = "SM_OverflowCakeTile"
SPONGE, GLAZE, CREAM = 0, 1, 5
BOTTOM, TOP = 0.009, 0.462
SPONGE_SIDE_STEPS, SPONGE_CORNER_STEPS = 7, 7
SPONGE_COLUMNS = 4 * (SPONGE_SIDE_STEPS + SPONGE_CORNER_STEPS)


def border_path(steps, corner_steps=None):
    """Sample evenly along the straight and rounded parts of each side."""
    radius, center = .141, .832
    straight = 2 * center
    arc = pi * radius / 2
    for side in range(4):
        c, s = cos(side * pi / 2), sin(side * pi / 2)
        if corner_steps is None:
            distances = [(straight + arc) * step / steps for step in range(steps)]
        else:
            distances = [straight * step / steps for step in range(steps)]
            distances += [straight + arc * step / corner_steps for step in range(corner_steps)]
        for distance in distances:
            if distance < straight:
                u, v = -center + distance, -center - radius
                nx, ny = 0, -1
            else:
                theta = (distance - straight) / radius
                nx, ny = sin(theta), -cos(theta)
                u, v = center + radius * nx, -center + radius * ny
            yield u*c - v*s, u*s + v*c, nx*c - ny*s, nx*s + ny*c, tau * (side + distance / (straight + arc))


class CakeMesh:
    def __init__(self):
        self.points = []
        self.faces = []
        self.parts = []
        self.smooth = []

    def face(self, vertices, part, smooth=True):
        self.faces.append(tuple(vertices))
        self.parts.append(part)
        self.smooth.append(smooth)

    def tube(self, rings, part, *, descending=False, cap=True):
        first = len(self.points)
        sides = len(rings[0])
        for ring in rings:
            self.points.extend(ring)
        for row in range(len(rings) - 1):
            for i in range(sides):
                a, b = first + row*sides + i, first + row*sides + (i+1) % sides
                vertices = (a, b, b+sides, a+sides)
                self.face(vertices[::-1] if descending else vertices, part)
        if cap:
            for row, reverse in ((0, not descending), (len(rings) - 1, descending)):
                start = first + row*sides
                rim = tuple(range(start, start + sides))
                self.face(rim[::-1] if reverse else rim, part, smooth=part != SPONGE)

    def ribbon(self, columns, part):
        first = len(self.points)
        rows = len(columns[0])
        for column in columns:
            self.points.extend(column)
        for i in range(len(columns)):
            a, b = first + i*rows, first + ((i+1) % len(columns))*rows
            for row in range(rows - 1):
                self.face((a+row, a+row+1, b+row+1, b+row), part)

    def export(self):
        # Extend the sponge downward by 30 mesh cm (4.5 game cm).
        # The playing surface and raised icing keep their existing heights.
        xy = .499 / max(max(abs(x), abs(y)) for x, y, _ in self.points)
        vertices = [(x*xy, y*xy, .5 + (min(z, TOP) - TOP) * 1.30 / (TOP - BOTTOM)
                     + max(z - TOP, 0) * 1.07) for x, y, z in self.points]
        mesh = bpy.data.meshes.new(NAME)
        mesh.from_pydata(vertices, [], self.faces)
        mesh.update()
        obj = bpy.data.objects.new(NAME, mesh)
        bpy.context.collection.objects.link(obj)
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj

        outline = list(border_path(SPONGE_SIDE_STEPS, SPONGE_CORNER_STEPS))
        distance = [0.0]
        for a, b in zip(outline, outline[1:] + outline[:1]):
            distance.append(distance[-1] + hypot(b[0] - a[0], b[1] - a[1]))

        uv = mesh.uv_layers.new(name="CakeSurface")
        recipe = mesh.uv_layers.new(name="CakePart")
        for polygon, part, smooth in zip(mesh.polygons, self.parts, self.smooth):
            polygon.use_smooth = smooth
            for index in polygon.loop_indices:
                x, y, z = self.points[mesh.loops[index].vertex_index]
                if part == SPONGE:
                    column = mesh.loops[index].vertex_index % SPONGE_COLUMNS
                    if column == 0 and any(v % SPONGE_COLUMNS == SPONGE_COLUMNS - 1 for v in polygon.vertices):
                        column = SPONGE_COLUMNS
                    uv.data[index].uv = (distance[column] / distance[-1], (z - BOTTOM) / (.423 - BOTTOM))
                elif part == CREAM:
                    uv.data[index].uv = (0.0, max(0.0, min(1.0, (TOP - z) / .16)))
                else:
                    uv.data[index].uv = ((x + .70) / 1.40, (y + .70) / 1.40)
                recipe.data[index].uv = ((part + .5) / 8, .5)
        obj.data.materials.append(bpy.data.materials.new("M_OverflowCakeTile"))
        mesh.calc_loop_triangles()
        triangles = len(mesh.loop_triangles)
        if mesh.validate() or not 2500 <= triangles <= 5000:
            raise RuntimeError(f"Invalid game mesh ({triangles} triangles)")
        for triangle in mesh.loop_triangles:
            if triangle.area <= 1e-10:
                raise RuntimeError("The cake mesh contains a degenerate triangle")
            part = self.parts[triangle.polygon_index]
            is_top = part == GLAZE or (part == CREAM
                and all(self.points[index][2] >= TOP for index in triangle.vertices))
            if is_top and triangle.normal.z <= 0:
                raise RuntimeError("A triangle on the cake top is degenerate or faces downward")
        bpy.ops.export_scene.gltf(filepath=str(SOURCE / f"{NAME}.glb"), export_format="GLB",
                                  use_selection=True, export_yup=True)
        bounds = [(round(100 * min(a), 3), round(100 * max(a), 3)) for a in zip(*vertices)]
        print(f"{NAME}: {triangles} triangles, {len(vertices)} mesh points, cm bounds {bounds}")


def cake_body(mesh):
    outline = list(border_path(SPONGE_SIDE_STEPS, SPONGE_CORNER_STEPS))
    # The cut texture handles fine transitions between the large sponge courses.
    courses = ((BOTTOM, .990), (.014, 1.010), (.023, 1.024), (.038, 1.027),
               (.156, 1.027), (.180, 1.021),
               (.250, 1.029), (.347, 1.025), (.410, 1.028), (.423, 1.006))
    mesh.tube([[(x*scale, y*scale, z) for x, y, *_ in outline] for z, scale in courses], SPONGE)


def flowing_cream(mesh):
    # Distances around the perimeter are expressed in side lengths, with wraparound.
    flows = (
        (.19, .096, .073), (.48, .167, .094), (.77, .076, .068),
        (1.14, .056, .076), (1.37, .149, .082), (1.69, .112, .101),
        (2.16, .143, .087), (2.45, .072, .066), (2.73, .158, .115),
        (3.11, .090, .078), (3.43, .163, .101), (3.77, .108, .081),
    )
    columns = []
    for x, y, nx, ny, angle in border_path(34, 12):
        position = 4 * angle / tau
        depth = .021
        for center, length, width in flows:
            distance = (position - center + 2) % 4 - 2
            width *= 1.24 if distance > 0 else 1.0
            depth += length * exp(-.50 * (distance / width)**2)
        swell = .005 * sin(3 * angle + .4) + .002 * cos(7 * angle)
        rim = .438 + swell
        # Round over the top lip, then turn back into the sponge at the hem.
        profile = (
            (-.123, TOP),
            (-.095, TOP + .011 + swell),
            (-.056, TOP + .024 + swell),
            (-.019, TOP + .018 + swell),
            (.022, rim + .016),
            (.043, rim - depth * .16),
            (.052, rim - depth * .47),
            (.053, rim - depth * .78),
            (.048, rim - depth * .94),
            (.039, rim - depth),
            (.012, rim - depth * .96),
        )
        columns.append([(x + nx*reach, y + ny*reach, z) for reach, z in profile])
    start = len(mesh.points)
    mesh.ribbon(columns, CREAM)
    # Share the cream's inner ring. A fan keeps collinear side samples from
    # producing zero-area triangles when the top is triangulated.
    center = len(mesh.points)
    mesh.points.append((0, 0, TOP))
    for i in range(len(columns)):
        a = start + i*len(columns[0])
        b = start + ((i+1) % len(columns))*len(columns[0])
        mesh.face((center, a, b), GLAZE)


def paint_pattern(style, size):
    """Bake the approved icing lines into an anti-aliased height mask."""
    mask = np.zeros((size, size))
    lines = []
    if style == "lattice":
        for sign in (-1, 1):
            for offset in (-.68, -.34, 0, .34, .68):
                left, right = max(-.57, -.57-offset), min(.57, .57-offset)
                lines.append(((left, sign*(left+offset)), (right, sign*(right+offset))))
    elif style == "ripple":
        for offset in (-.43, -.21, 0, .21, .43):
            lines.append([(t, .06*sin(t*9)+offset) for t in np.linspace(-.6, .6, 41)])
    elif style == "rings":
        for radius in (.14, .29, .45):
            lines.append([(radius*cos(t), radius*sin(t)) for t in np.linspace(0, tau, 65)])
    elif style in ("petals", "sun"):
        loops = 5 if style == "petals" else 8
        for i in range(loops):
            c, s = cos(i*tau/loops), sin(i*tau/loops)
            path = [(.35+.22*cos(t), .082*sin(t)) for t in np.linspace(0, tau, 33)]
            lines.append([(u*c-v*s, u*s+v*c) for u, v in path])
        lines.append(((-.001, 0), (.001, 0)))
    else:
        for v in (-.32, 0, .32):
            for side in (-1, 1):
                lines.append([(side*.48*sin(pi*t), v+.15*(2*t-1)) for t in np.linspace(0, 1, 25)])

    for line in lines:
        pixels = np.array([(x / 1.40 + .5, .5 - y / 1.40) for x, y in line]) * (size - 1)
        radius = (.032 if len(line) == 2 and style in ("petals", "sun") else .015) * size/1.4
        for a, b in zip(pixels, pixels[1:]):
            left, top = np.maximum(0, np.floor(np.minimum(a, b) - radius - 1)).astype(int)
            right, bottom = np.minimum(size, np.ceil(np.maximum(a, b) + radius + 2)).astype(int)
            y, x = np.mgrid[top:bottom, left:right]
            delta = b - a
            t = np.clip(((x-a[0])*delta[0] + (y-a[1])*delta[1]) / np.dot(delta, delta), 0, 1)
            distance = np.hypot(x - a[0] - t*delta[0], y - a[1] - t*delta[1])
            target = mask[top:bottom, left:right]
            profile = np.clip(1.0 - (distance / radius)**2, 0, 1)
            np.maximum(target, profile**.65, out=target)
    return mask


def write_atlas():
    cell, padding = 512, 16
    size = cell - 2*padding
    atlas = np.zeros((2*cell, 4*cell))
    for index, style in enumerate(("ripple", "rings", "lattice", "petals", "sun", "leaves")):
        x, y = index % 4 * cell, index // 4 * cell
        atlas[y:y+cell, x:x+cell] = np.pad(paint_pattern(style, size), padding, mode="edge")

    # Fine air pockets over a coarser crumb. Edge padding protects the mask at mips.
    rng = np.random.default_rng(2871)
    fine = rng.normal(0, .075, (size, size))
    coarse = np.repeat(np.repeat(rng.normal(0, .085, (size//6, size//6)), 6, axis=0), 6, axis=1)
    # Wrap the crumb around the whole sponge so there is no texture jump at the join.
    fine[:, -1] = fine[:, 0]
    coarse[:, -1] = coarse[:, 0]
    pores = np.maximum(-coarse - .105, 0) * 1.9
    atlas[cell:, 2*cell:3*cell] = np.pad(np.clip(.68 + fine + coarse - pores, 0, 1),
                                       padding, mode="edge")
    raw = np.rint(atlas * 255).astype(np.uint8)

    def chunk(kind, contents):
        return (struct.pack(">I", len(contents)) + kind + contents
                + struct.pack(">I", zlib.crc32(kind + contents)))

    # RGB PNG keeps UE's mask compression and the red channel sampling conventional.
    scanlines = b"".join(b"\0" + row.tobytes() for row in np.repeat(raw[..., None], 3, axis=2))
    header = struct.pack(">2I5B", raw.shape[1], raw.shape[0], 8, 2, 0, 0, 0)
    (SOURCE / "T_OverflowCakeMasks.png").write_bytes(
        b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
        + chunk(b"IDAT", zlib.compress(scanlines, 9)) + chunk(b"IEND", b"")
    )


if __name__ == "__main__":
    SOURCE.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    cake = CakeMesh()
    cake_body(cake)
    flowing_cream(cake)
    cake.export()
    write_atlas()
