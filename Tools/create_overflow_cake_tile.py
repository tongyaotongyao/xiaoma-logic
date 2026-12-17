"""Build the accepted dripping cake study as a single game mesh and mask atlas.

Run with Blender 4.0 in background mode:
    blender -b --factory-startup --python-exit-code 1 --python Tools/create_overflow_cake_tile.py

Profile equations, drip placement and the six decorations are adapted from
Saved/CakeTileStudy/render_cake_tile_dripping.py. This file is self-contained
because the study and its renders live in the ignored Saved directory.
"""
from math import cos, pi, sin, tau
from pathlib import Path
import struct
import zlib

import bpy
import numpy as np


SOURCE = Path(__file__).resolve().parents[1] / "Content" / "ImportSource" / "Board"
NAME = "SM_OverflowCakeTile"
SPONGE, GLAZE, FRILL, FOLD, DRIP, CREAM, PEARL = range(7)
BOTTOM, TOP = 0.009, 0.462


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
                u, v = center + radius * nx, -center + radius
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
        # Preserve the study footprint and keep the board datum at -50 / +50 cm.
        xy = .499 / max(max(abs(x), abs(y)) for x, y, _ in self.points)
        vertices = [(x*xy, y*xy, -.5 + (min(z, TOP) - BOTTOM) / (TOP - BOTTOM)
                     + max(z - TOP, 0) * 1.07) for x, y, z in self.points]
        mesh = bpy.data.meshes.new(NAME)
        mesh.from_pydata(vertices, [], self.faces)
        mesh.update()
        obj = bpy.data.objects.new(NAME, mesh)
        bpy.context.collection.objects.link(obj)
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj

        uv = mesh.uv_layers.new(name="CakeSurface")
        recipe = mesh.uv_layers.new(name="CakePart")
        for polygon, part, smooth in zip(mesh.polygons, self.parts, self.smooth):
            polygon.use_smooth = smooth
            normal = polygon.normal
            for index in polygon.loop_indices:
                x, y, z = self.points[mesh.loops[index].vertex_index]
                if part == SPONGE:
                    u = y if abs(normal.x) > abs(normal.y) else x
                    uv.data[index].uv = ((u + 1) * .5, (z - BOTTOM) / (.423 - BOTTOM))
                else:
                    uv.data[index].uv = ((x + .70) / 1.40, (y + .70) / 1.40)
                recipe.data[index].uv = ((part + .5) / 8, .5)
        obj.data.materials.append(bpy.data.materials.new("M_OverflowCakeTile"))
        mesh.calc_loop_triangles()
        triangles = len(mesh.loop_triangles)
        if mesh.validate() or not 2500 <= triangles <= 5000:
            raise RuntimeError(f"Invalid game mesh ({triangles} triangles)")
        bpy.ops.export_scene.gltf(filepath=str(SOURCE / f"{NAME}.glb"), export_format="GLB",
                                  use_selection=True, export_yup=True)
        bounds = [(round(100 * min(a), 3), round(100 * max(a), 3)) for a in zip(*vertices)]
        print(f"{NAME}: {triangles} triangles, {len(vertices)} mesh points, cm bounds {bounds}")


def cake_body(mesh):
    outline = list(border_path(3, 3))
    # The cut texture handles fine transitions between the large sponge courses.
    courses = ((BOTTOM, 1.005), (.023, 1.027), (.156, 1.027), (.180, 1.021),
               (.250, 1.029), (.347, 1.025), (.410, 1.028), (.423, 1.006))
    mesh.tube([[(x*scale, y*scale, z) for x, y, *_ in outline] for z, scale in courses], SPONGE)
    rim = outline
    glaze = ((.407, .977), (.426, .994), (.450, .994), (TOP, .982))
    # The sponge core closes the underside of the cap.
    mesh.tube([[(x*scale, y*scale, z) for x, y, *_ in rim] for z, scale in glaze], GLAZE)


def frosting_folds(mesh):
    for part, inset, base, phase, width, relief in (
        (FRILL, -.019, .425, 1.06, .140, .047),
        (FOLD, .031, .488, 0, .141, .066),
    ):
        columns = []
        for u, v, nx, ny, angle in border_path(16):
            scallop = .5 + .5*sin(6*angle + phase + .16*sin(12*angle))
            column = []
            for t in (0, .35, .65, .87, 1):
                bulge = sin(pi*t)**1.2
                wave = .5 + .5*sin(6*angle + phase - .8*t)
                reach = -inset + width*(t - .56) + .025*scallop*t - .047*t**5
                if part == FRILL and t > .58:
                    reach = max(reach, .040 * min(1, (t - .58)/.26))
                height = base + relief*bulge*(.57 + .43*wave) + .044*sin(6*angle + phase)*t**1.4 - .049*t*t
                column.append((u + nx*reach, v + ny*reach, height))
            columns.append(column)
        mesh.ribbon(columns, part)


def overflowing_icing(mesh):
    sides = (
        ((-.74,.091,.048),(-.46,.163,.061),(-.14,.102,.052),(.15,.208,.068),(.46,.112,.050),(.76,.160,.056)),
        ((-.75,.133,.054),(-.41,.099,.050),(-.12,.183,.068),(.23,.112,.052),(.54,.169,.059),(.77,.094,.047)),
        ((-.73,.159,.058),(-.40,.115,.051),(-.07,.194,.065),(.25,.090,.049),(.55,.143,.057),(.76,.105,.047)),
        ((-.76,.104,.049),(-.48,.190,.064),(-.17,.100,.051),(.14,.148,.052),(.45,.197,.064),(.76,.109,.048)),
    )
    for side, drips in enumerate(sides):
        ca, sa = cos(side*pi/2), sin(side*pi/2)
        for center, length, width in drips:
            stages = (
                (.493, -.974, .74, .020), (.442, -1.007, 1.00, .023),
                (.404, -1.024, .73, .017), (.405 - length*.54, -1.030, .56, .018),
                (.405 - length, -1.035, .20, .007),
            )
            rings = []
            for z, v, mult, depth in stages:
                ring = []
                for j in range(6):
                    phi = tau*j/6 + pi/6
                    u = center + width*mult*cos(phi)
                    offset = v + depth*sin(phi)
                    ring.append((u*ca - offset*sa, u*sa + offset*ca, z))
                rings.append(ring)
            mesh.tube(rings, DRIP, descending=True)


def piped_border(mesh):
    for side in range(4):
        ca, sa = cos(side*pi/2), sin(side*pi/2)
        for i in range(9):
            center = -.68 + i*.17
            rings = []
            for t in (0, .24, .60, 1):
                bulk = sin(pi*(.074 + .89*t))**.68 * (1.18 - .46*t)
                u = center + (t - .48)*.208
                ring = []
                for j in range(6):
                    theta = j*tau/6 + .45*t
                    groove = 1 + .16*cos(3*theta - 2.4*t)
                    v = -.807 + .014*sin(pi*t) + .066*cos(theta)*bulk*groove
                    z = .479 + .022*bulk + .050*sin(theta)*bulk*groove
                    ring.append((u*ca - v*sa, u*sa + v*ca, z))
                rings.append(ring)
            mesh.tube(rings, CREAM)

    for x in (-.795, .795):
        for y in (-.795, .795):
            swirl = [[(x + radius*cos(j*tau/8 + twist), y + radius*sin(j*tau/8 + twist), z)
                      for j in range(8)]
                     for z, radius, twist in ((.469,.073,0), (.511,.060,.27),
                                              (.568,.043,.54), (.616,.019,1.08))]
            mesh.tube(swirl, CREAM)
            pearl = [[(x + radius*cos(j*tau/8), y + radius*sin(j*tau/8), z)
                      for j in range(8)]
                     for z, radius in ((.601,.015), (.627,.034), (.652,.011))]
            mesh.tube(pearl, PEARL)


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
        radius = (.032 if len(line) == 2 and style in ("petals", "sun") else .012) * size/1.4
        for a, b in zip(pixels, pixels[1:]):
            left, top = np.maximum(0, np.floor(np.minimum(a, b) - radius - 1)).astype(int)
            right, bottom = np.minimum(size, np.ceil(np.maximum(a, b) + radius + 2)).astype(int)
            y, x = np.mgrid[top:bottom, left:right]
            delta = b - a
            t = np.clip(((x-a[0])*delta[0] + (y-a[1])*delta[1]) / np.dot(delta, delta), 0, 1)
            distance = np.hypot(x - a[0] - t*delta[0], y - a[1] - t*delta[1])
            target = mask[top:bottom, left:right]
            np.maximum(target, np.clip(radius + .65 - distance, 0, 1), out=target)
    return mask


def write_atlas():
    cell, padding = 256, 8
    size = cell - 2*padding
    atlas = np.zeros((2*cell, 4*cell))
    for index, style in enumerate(("ripple", "ripple", "lattice", "petals", "sun", "leaves")):
        x, y = index % 4 * cell, index // 4 * cell
        atlas[y:y+cell, x:x+cell] = np.pad(paint_pattern(style, size), padding, mode="edge")

    # Fine air pockets over a coarser crumb. Edge padding protects the mask at mips.
    rng = np.random.default_rng(2871)
    fine = rng.normal(0, .075, (size, size))
    coarse = np.repeat(np.repeat(rng.normal(0, .09, (size//3, size//3)), 3, axis=0), 3, axis=1)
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
    frosting_folds(cake)
    overflowing_icing(cake)
    piped_border(cake)
    cake.export()
    write_atlas()
