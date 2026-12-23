"""Build the cake mesh, decoration masks and baked PBR surface atlases.

Run with Blender 4.0 in background mode:
    blender -b --factory-startup --python-exit-code 1 --python Tools/create_overflow_cake_tile.py

The sponge profile and six decorations are adapted from
Saved/CakeTileStudy/render_cake_tile_dripping.py. This file is self-contained
because the study and its renders live in the ignored Saved directory.
"""
from collections import Counter
from math import cos, exp, hypot, pi, sin, tau
from pathlib import Path
import struct
import zlib

import bpy
import numpy as np


SOURCE = Path(__file__).resolve().parents[1] / "Content" / "ImportSource" / "Board"
NAME = "SM_OverflowCakeTile"
SPONGE, GLAZE, FIRST_PIPING, CREAM = 0, 1, 2, 8
BOTTOM, TOP = 0.009, 0.462
SPONGE_SIDE_STEPS, SPONGE_CORNER_STEPS = 20, 8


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
        self.surface_uv = []
        self.recipe_values = []
        self.wraps = []

    def face(self, vertices, part, smooth=True, wrap=False):
        self.faces.append(tuple(vertices))
        self.parts.append(part)
        self.smooth.append(smooth)
        self.wraps.append(wrap)

    def add_points(self, points, uv, values):
        self.points.extend(points)
        self.surface_uv.extend(uv)
        self.recipe_values.extend(values)

    def tube(self, rings, part, distances=None):
        first = len(self.points)
        sides = len(rings[0])
        for row, ring in enumerate(rings):
            v = [(z - BOTTOM) / (.423 - BOTTOM) for _, _, z in ring] if part == SPONGE else (
                [row / (len(rings) - 1)] * sides)
            u = distances if distances is not None else [i / sides for i in range(sides)]
            self.add_points(ring, list(zip(u, v)), v if part == SPONGE else
                            [max(0, min(1, (z - TOP) / .16)) for _, _, z in ring])
        for row in range(len(rings) - 1):
            for i in range(sides):
                a, b = first + row*sides + i, first + row*sides + (i+1) % sides
                self.face((a, b, b+sides, a+sides), part, wrap=i == sides - 1)
        for row, reverse in ((0, True), (len(rings) - 1, False)):
            start = first + row*sides
            rim = tuple(range(start, start + sides))
            self.face(rim[::-1] if reverse else rim, part, smooth=False)

    def ribbon(self, columns, part, *, closed=True):
        first = len(self.points)
        rows = len(columns[0])
        midline = [column[rows // 2] for column in columns]
        distances = path_distances(midline, closed)
        for column, u in zip(columns, distances):
            values = [max(0, min(1, ((TOP-z) if part == CREAM else (z-TOP)) / .16))
                      for _, _, z in column]
            self.add_points(column, [(u, 1 - row/(rows-1)) for row in range(rows)], values)
        for i in range(len(columns) if closed else len(columns) - 1):
            a, b = first + i*rows, first + ((i+1) % len(columns))*rows
            for row in range(rows - 1):
                self.face((a+row, a+row+1, b+row+1, b+row), part, wrap=i == len(columns)-1)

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

        uv = mesh.uv_layers.new(name="CakeSurface")
        recipe = mesh.uv_layers.new(name="CakePart")
        for polygon, part, smooth, wrap in zip(mesh.polygons, self.parts, self.smooth, self.wraps):
            polygon.use_smooth = smooth
            for index, vertex in zip(polygon.loop_indices, polygon.vertices):
                x, y, _ = self.points[vertex]
                if part == GLAZE or not smooth:
                    # Flat caps need a planar UV so the tangent basis stays valid.
                    u, v = (x + .70) / 1.40, (y + .70) / 1.40
                else:
                    u, v = self.surface_uv[vertex]
                    if wrap and u == 0:
                        u = 1
                uv.data[index].uv = (u, v)
                recipe.data[index].uv = ((part + .5) / 16, self.recipe_values[vertex])
        obj.data.materials.append(bpy.data.materials.new("M_OverflowCakeTile"))
        mesh.calc_loop_triangles()
        triangles = len(mesh.loop_triangles)
        if mesh.validate() or not 20000 <= triangles <= 38000:
            raise RuntimeError(f"Invalid game mesh ({triangles} triangles)")
        recipes = Counter()
        for triangle in mesh.loop_triangles:
            if triangle.area <= 1e-10:
                raise RuntimeError("The cake mesh contains a degenerate triangle")
            part = self.parts[triangle.polygon_index]
            recipes[part] += 1
            is_top = part == GLAZE or (part == CREAM
                and all(self.points[index][2] >= TOP for index in triangle.vertices))
            if is_top and triangle.normal.z <= 0:
                raise RuntimeError("A triangle on the cake top is degenerate or faces downward")
        if set(recipes) != set(range(CREAM + 1)) or any(
            recipes[part] < 180 for part in range(FIRST_PIPING, CREAM)
        ):
            raise RuntimeError(f"Missing regional piping: {recipes}")
        # MikkTSpace works with triangles and quads. Only the flat caps are n-gons.
        caps = obj.modifiers.new("Triangulate caps", "TRIANGULATE")
        caps.min_vertices = 5
        bpy.ops.object.modifier_apply(modifier=caps.name)
        bpy.ops.export_scene.gltf(filepath=str(SOURCE / f"{NAME}.glb"), export_format="GLB",
                                  use_selection=True, export_yup=True, export_tangents=True)
        bounds = [(round(100 * min(a), 3), round(100 * max(a), 3)) for a in zip(*vertices)]
        print(f"{NAME}: {triangles} triangles, {len(vertices)} mesh points, cm bounds {bounds}")
        print(f"Piping triangles by region: {[recipes[part] for part in range(FIRST_PIPING, CREAM)]}")


def path_distances(points, closed):
    distance = [0.0]
    ends = points[1:] + points[:1] if closed else points[1:]
    for a, b in zip(points, ends):
        distance.append(distance[-1] + hypot(*(end-start for start, end in zip(a, b))))
    return [value / distance[-1] for value in distance[:len(points)]]


def cake_body(mesh):
    outline = list(border_path(SPONGE_SIDE_STEPS, SPONGE_CORNER_STEPS))
    # Recess the buttercream and jam within the rounded edges of the sponge.
    courses = ((BOTTOM, .990), (.014, 1.010), (.023, 1.024), (.038, 1.027),
               (.080, 1.027), (.091, 1.017), (.102, 1.010), (.140, 1.011),
               (.153, 1.016), (.167, 1.011), (.187, 1.014), (.198, 1.026),
               (.250, 1.029), (.272, 1.027), (.286, 1.015), (.301, 1.012),
               (.333, 1.013), (.348, 1.021), (.364, 1.027), (.410, 1.028), (.423, 1.006))
    rings = []
    for z, scale in courses:
        ring = []
        for x, y, _, _, angle in outline:
            variation = (.0018*sin(7*angle + z*31) + .0012*cos(19*angle - z*44)
                         + .0007*sin(43*angle + z*59))
            ring.append((x*(scale + variation), y*(scale + variation), z))
        rings.append(ring)
    mesh.tube(rings, SPONGE, path_distances([point[:2] for point in outline], True))


def flowing_cream(mesh):
    # Distances around the perimeter are expressed in side lengths, with wraparound.
    flows = (
        (.19, .096, .073), (.48, .167, .094), (.77, .076, .068),
        (1.14, .056, .076), (1.37, .149, .082), (1.69, .112, .101),
        (2.16, .143, .087), (2.45, .072, .066), (2.73, .158, .115),
        (3.11, .090, .078), (3.43, .163, .101), (3.77, .108, .081),
    )
    columns = []
    for x, y, nx, ny, angle in border_path(32, 10):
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
    # Shallow, broad swirls are part of the silhouette under grazing light.
    perimeter = [column[0] for column in columns]
    previous = [start + i*len(columns[0]) for i in range(len(columns))]
    for fraction in (.83, .66, .48, .31, .15):
        ring = []
        for x, y, _ in perimeter:
            angle = np.arctan2(y, x)
            ripple = .0022*sin(fraction*17 + 2.0*sin(angle)) + .0015*cos(3*angle + fraction*4)
            ring.append((x*fraction, y*fraction, TOP + .004*(1-fraction) + ripple))
        first = len(mesh.points)
        mesh.add_points(ring, [(0, 0)] * len(ring), [.4] * len(ring))
        current = list(range(first, first+len(ring)))
        for i in range(len(ring)):
            j = (i+1) % len(ring)
            mesh.face((current[i], previous[i], previous[j], current[j]), GLAZE)
        previous = current
    center = len(mesh.points)
    mesh.add_points([(0, 0, TOP + .003)], [(0, 0)], [.4])
    for i in range(len(previous)):
        mesh.face((center, previous[i], previous[(i+1) % len(previous)]), GLAZE)


def decorations():
    """Yield strokes and dollops in the same order as the board's region palette."""
    wave = []
    for row, y in enumerate((-.42, -.14, .14, .42)):
        wave.append(([(x, y + .078*sin(8*x + row*.36), .102)
                      for x in np.linspace(-.61, .61, 35)], False, .047))
    yield wave, []

    spiral = []
    for t in np.linspace(0, 2.45*tau, 104):
        radius = .027 + .037*t
        spiral.append((radius*cos(t), radius*sin(t), .118))
    yield [(spiral, False, .054)], [(-.59, .32, .058, .105), (-.48, .47, .044, .079)]

    weave = []
    offsets = (-.23, 0, .23)
    for axis in range(2):
        for row, offset in enumerate(offsets):
            line = []
            for t in np.linspace(-.49, .49, 43):
                crossing = sum((.041 if (row + column + axis) % 2 == 0 else -.036)
                               * exp(-((t - at) / .068)**2)
                               for column, at in enumerate(offsets))
                u, v = (t, offset) if axis == 0 else (offset, t)
                line.append(((u-v)*.7071, (u+v)*.7071, .091 + crossing))
            weave.append((line, False, .043))
    yield weave, []

    petals = []
    for i in range(5):
        c, s = cos(i*tau/5), sin(i*tau/5)
        loop = []
        for t in np.linspace(0, tau, 40, endpoint=False):
            u, v = .342 + .212*cos(t), .116*sin(t)*(1 + .15*cos(t))
            loop.append((u*c-v*s, u*s+v*c, .108 + .012*cos(t)))
        petals.append((loop, True, .042))
    yield petals, [(0, 0, .095, .150)]

    star = []
    for t in np.linspace(0, tau, 120, endpoint=False):
        radius = .426 + .13*cos(8*t) + .023*cos(16*t)
        star.append((radius*cos(t), radius*sin(t), .111))
    yield [(star, True, .045)], [(0, 0, .117, .152)] + [
        (.22*cos(i*tau/8), .22*sin(i*tau/8), .044, .081) for i in range(8)
    ]

    diamonds = []
    for radius in (.31, .62):
        # Follow a diamond with gently rounded vertices and straight-looking sides.
        line = []
        for t in np.linspace(0, tau, 72, endpoint=False):
            c, s = cos(t), sin(t)
            scale = radius / (abs(c)**1.14 + abs(s)**1.14)**(1/1.14)
            line.append((scale*c, scale*s, .112))
        diamonds.append((line, True, .041))
    yield diamonds, [(0, 0, .076, .134), *[
        (.31*cos(pi/4 + i*tau/4), .31*sin(pi/4 + i*tau/4), .038, .075) for i in range(4)
    ]]


def pipe_icing(mesh, designs):
    for region, (strokes, dots) in enumerate(designs):
        part = FIRST_PIPING + region
        for points, closed, width in strokes:
            rings = []
            for i, (x, y, crest) in enumerate(points):
                before = points[(i-1) % len(points)] if closed else points[max(0, i-1)]
                after = points[(i+1) % len(points)] if closed else points[min(len(points)-1, i+1)]
                dx, dy = after[0] - before[0], after[1] - before[1]
                length = hypot(dx, dy)
                nx, ny = -dy / length, dx / length
                taper = 1.0 if closed else (.12, .37, .67, .83, .93, .97, 1)[min(i, len(points)-1-i, 6)]
                ring = []
                # The two bottom edges sink into the glaze, leaving only the
                # rounded upper section and omitting hidden underside triangles.
                for side in range(9):
                    angle = side*pi/8
                    flute = 1.0 + .060*cos(5*angle + .12*i) + .022*sin(9*angle - .16*i)
                    rim = width*taper*flute*cos(angle)
                    rise = crest*taper**2*flute*sin(angle)
                    ring.append((x + nx*rim, y + ny*rim, TOP - .007 + rise))
                rings.append(ring)
            mesh.ribbon(rings, part, closed=closed)
        for x, y, width, height in dots:
            rings = []
            for z, radius in ((-.013, .73), (.004, .94), (.015, 1), (height*.32, .98),
                              (height*.52, .89), (height*.69, .72), (height*.80, .58),
                              (height*.88, .46), (height*.96, .23), (height, .09)):
                ring = []
                for side in range(20):
                    angle = side*tau/20
                    r = width*radius*(1 + .14*cos(5*angle - 8*z))
                    ring.append((x + r*cos(angle), y + r*sin(angle), TOP + z))
                rings.append(ring)
            mesh.tube(rings, part)


def paint_pattern(strokes, dots, size):
    """Bake a soft grounding shadow beneath the raised icing."""
    mask = np.zeros((size, size))
    for points, closed, width in strokes:
        line = points + points[:1] if closed else points
        pixels = np.array([(x / 1.40 + .5, .5 - y / 1.40) for x, y, _ in line]) * (size - 1)
        radius = (width + .022) * size/1.4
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
    for x, y, width, _ in dots:
        cx, cy = (x / 1.4 + .5) * (size - 1), (.5 - y / 1.4) * (size - 1)
        row, column = np.ogrid[:size, :size]
        radius = (width + .023) * size/1.4
        falloff = np.clip(1 - ((row-cy)**2 + (column-cx)**2) / radius**2, 0, 1)
        np.maximum(mask, falloff**.65, out=mask)
    return mask


def write_atlas(designs):
    cell, padding = 512, 16
    size = cell - 2*padding
    atlas = np.zeros((2*cell, 4*cell))
    for index, (strokes, dots) in enumerate(designs):
        x, y = index % 4 * cell, index // 4 * cell
        atlas[y:y+cell, x:x+cell] = np.pad(paint_pattern(strokes, dots, size), padding, mode="edge")

    write_png("T_OverflowCakeMasks", np.repeat(atlas[..., None], 3, axis=2))


def write_png(name, pixels):
    raw = np.rint(np.clip(pixels, 0, 1) * 255).astype(np.uint8)

    def chunk(kind, contents):
        return (struct.pack(">I", len(contents)) + kind + contents
                + struct.pack(">I", zlib.crc32(kind + contents)))

    # RGB PNG keeps UE's mask compression and the red channel sampling conventional.
    scanlines = b"".join(b"\0" + row.tobytes() for row in raw)
    header = struct.pack(">2I5B", raw.shape[1], raw.shape[0], 8, 2, 0, 0, 0)
    (SOURCE / f"{name}.png").write_bytes(
        b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
        + chunk(b"IDAT", zlib.compress(scanlines, 9)) + chunk(b"IEND", b"")
    )


def periodic_noise(rng, size, cells_x, cells_y):
    lattice = rng.normal(0, 1, (cells_y, cells_x)).astype(np.float32)
    x = np.arange(size, dtype=np.float32) * cells_x / size
    y = np.arange(size, dtype=np.float32) * cells_y / size
    ix, iy = x.astype(int), y.astype(int)
    fx, fy = x-ix, y-iy
    fx, fy = fx*fx*(3-2*fx), (fy*fy*(3-2*fy))[:, None]
    rows = lattice[:, ix]*(1-fx) + lattice[:, (ix+1) % cells_x]*fx
    return rows[iy]*(1-fy) + rows[(iy+1) % cells_y]*fy


def air_cells(rng, size, count, min_radius, max_radius):
    """Stamp irregular concave cells with torn rims across periodic edges."""
    depth = np.zeros((size, size), dtype=np.float32)
    rim = np.zeros_like(depth)
    for _ in range(count):
        cx, cy = rng.integers(0, size, 2)
        radius = min_radius + (max_radius-min_radius)*rng.random()**2.6
        extent = int(1.5*radius + 2)
        x = np.arange(-extent, extent + 1)
        angle, phase = rng.uniform(0, tau, 2)
        dx = x[None, :]*cos(angle) + x[:, None]*sin(angle)
        dy = x[:, None]*cos(angle) - x[None, :]*sin(angle)
        dy /= rng.uniform(.47, .95)
        theta = np.arctan2(dy, dx)
        distance = np.hypot(dx, dy) / (radius * (1 + .16*np.cos(3*theta + phase)
                                                         + .07*np.cos(7*theta - phase)))
        target = np.ix_((cy+x) % size, (cx+x) % size)
        bowl = np.clip((1.02-distance)/.70, 0, 1)
        depth[target] = np.maximum(depth[target], rng.uniform(.32, 1)*bowl**.73)
        bank = np.exp(-((distance-1.02)/.17)**2) * (0.6 + .4*np.cos(3*theta + phase))
        rim[target] = np.maximum(rim[target], bank)
    return depth, rim


def bake_surfaces():
    """Pack tangent normals and linear AO, perceptual roughness and tint modulation."""
    cell, padding = 1024, 32
    size = cell - 2*padding
    normals = np.zeros((2*cell, 2*cell, 3), dtype=np.float32)
    response = np.zeros_like(normals)
    rng = np.random.default_rng(2871)
    noise = lambda x, y: periodic_noise(rng, size, x, y)
    coarse, grain, dust = noise(19, 17), noise(88, 92), noise(233, 229)
    crumb, crumb_rim = air_cells(rng, size, 5100, 1.25, 12.7)
    cheese, cheese_rim = air_cells(rng, size, 1250, 1.0, 6.4)
    fruit, _ = air_cells(rng, size, 850, 1.4, 8.2)
    x = np.arange(size)[None, :] / size
    y = np.arange(size)[:, None] / size
    drag = noise(3, 31)
    phase = tau*(28*y + .56*np.sin(tau*(2*x+y)) + .19*np.sin(tau*(3*x-2*y))) + .52*drag
    spread = np.sin(phase)*(.62 + .28*np.sin(tau*(2*x+y))) + .34*np.sin(2*phase+.4)
    ribbon = noise(5, 46)
    layers = (
        # Each height is measured in texel units. Concave walls cast local occlusion.
        (-3.9*crumb + .54*crumb_rim + .47*coarse + .36*grain + .12*dust,
         .99-.53*crumb, .80+.09*crumb+.035*grain, .92-.37*crumb+.08*coarse+.06*grain+.05*crumb_rim),
        (-1.48*cheese + .24*cheese_rim + .32*drag + .12*grain + .05*dust,
         .996-.32*cheese, .67+.095*cheese+.032*drag, .96-.26*cheese+.036*coarse+.025*drag),
        (-1.32*fruit + .48*spread + .31*noise(42, 52) + .09*grain,
         .99-.26*fruit, .45+.12*fruit+.05*spread, .93-.23*fruit+.075*spread+.07*coarse),
        (.64*spread + .35*ribbon + .21*drag + .055*dust,
         .975-.042*np.maximum(-spread, 0), .64+.055*spread+.036*ribbon,
         .962+.038*spread+.023*ribbon+.018*coarse),
    )
    for part, (height, ao, roughness, tint) in enumerate(layers):
        dx = (np.roll(height, 1, axis=1)-np.roll(height, -1, axis=1))*.5
        dy = (np.roll(height, 1, axis=0)-np.roll(height, -1, axis=0))*.5
        length = np.sqrt(1 + dx*dx + dy*dy)
        normal = .5 + .5*np.stack((dx/length, dy/length, 1/length), axis=-1)
        x0, y0 = part % 2 * cell, part // 2 * cell
        for atlas, pixels in ((normals, normal), (response, np.stack((ao, roughness, tint), axis=-1))):
            atlas[y0:y0+cell, x0:x0+cell] = np.pad(pixels, ((padding, padding), (padding, padding), (0, 0)),
                                                   mode="wrap")
    write_png("T_OverflowCakeNormal", normals)
    write_png("T_OverflowCakeSurface", response)


if __name__ == "__main__":
    SOURCE.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    cake = CakeMesh()
    designs = list(decorations())
    cake_body(cake)
    flowing_cream(cake)
    pipe_icing(cake, designs)
    cake.export()
    write_atlas(designs)
    bake_surfaces()
