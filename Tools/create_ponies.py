"""使用 Blender 4.0 生成高平滑度、细分曲面、精致双色配色的六色风格化 Q 版小马 GLB 模型。"""

import sys
from math import cos, pi, sin, sqrt
from pathlib import Path

import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree


ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "Content" / "ImportSource" / "Ponies"
OUTPUT.mkdir(parents=True, exist_ok=True)

# Grounded Blender metres. Blender -Y maps to +Y in the UE glTF import.
HEAD_PIVOT = Vector((0.0, -0.46, 1.10))

# 精致双色方案：柔和马卡龙浅色马身 + 鲜明对应主色鬃毛/尾巴/马鞍丝带，
# 兼顾童话质感与高空俯视下的六色高辨识度。
PALETTE = {
    "Blue": {
        "coat": (0.64, 0.82, 0.98, 1.0),
        "accent": (0.20, 0.48, 0.88, 1.0),
        "saddle": (0.14, 0.36, 0.76, 1.0),
        "blush": (0.98, 0.68, 0.74, 1.0),
    },
    "Brown": {
        "coat": (0.82, 0.66, 0.50, 1.0),
        "accent": (0.48, 0.27, 0.14, 1.0),
        "saddle": (0.66, 0.34, 0.16, 1.0),
        "blush": (0.94, 0.62, 0.58, 1.0),
    },
    "Pink": {
        "coat": (0.99, 0.78, 0.88, 1.0),
        "accent": (0.92, 0.34, 0.60, 1.0),
        "saddle": (0.86, 0.26, 0.52, 1.0),
        "blush": (0.98, 0.50, 0.66, 1.0),
    },
    "Red": {
        "coat": (0.96, 0.62, 0.62, 1.0),
        "accent": (0.82, 0.18, 0.24, 1.0),
        "saddle": (0.72, 0.14, 0.20, 1.0),
        "blush": (0.98, 0.44, 0.46, 1.0),
    },
    "Yellow": {
        "coat": (0.99, 0.88, 0.52, 1.0),
        "accent": (0.94, 0.62, 0.12, 1.0),
        "saddle": (0.88, 0.52, 0.10, 1.0),
        "blush": (0.98, 0.66, 0.54, 1.0),
    },
    "Mint": {
        "coat": (0.68, 0.94, 0.84, 1.0),
        "accent": (0.16, 0.72, 0.54, 1.0),
        "saddle": (0.12, 0.60, 0.46, 1.0),
        "blush": (0.96, 0.70, 0.74, 1.0),
    },
}


def material(name, rgba, roughness=0.66, metallic=0.0):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = rgba
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Roughness"].default_value = roughness
        bsdf.inputs["Metallic"].default_value = metallic
    return mat


def finalize_part(obj, mat, subsurf_levels=1):
    obj.data.materials.append(mat)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.shade_smooth()
    if subsurf_levels > 0:
        mod = obj.modifiers.new(name="Subsurf", type="SUBSURF")
        mod.levels = subsurf_levels
        mod.render_levels = subsurf_levels
        bpy.ops.object.modifier_apply(modifier=mod.name)
    obj.select_set(False)
    return obj


def sphere(name, location, scale, mat, rot=(0, 0, 0), segments=18, rings=12, subsurf=1):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=segments, ring_count=rings, location=location, rotation=rot)
    obj = bpy.context.object
    obj.name = name
    obj.scale = scale
    return finalize_part(obj, mat, subsurf)


def rounded_limb(name, location, r_bot, r_top, depth, mat, rot=(0, 0, 0), vertices=16, subsurf=1):
    bpy.ops.mesh.primitive_cone_add(
        vertices=vertices, radius1=r_bot, radius2=r_top, depth=depth, location=location, rotation=rot
    )
    obj = bpy.context.object
    obj.name = name
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.bevel(offset=min(r_bot, r_top) * 0.22, segments=3, affect="EDGES")
    bpy.ops.object.mode_set(mode="OBJECT")
    return finalize_part(obj, mat, subsurf)


def mesh_part(name, vertices, faces, mat):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    return finalize_part(obj, mat, 0)


def eye_surface(head):
    bpy.context.view_layer.update()
    mesh = head.data
    mesh.calc_loop_triangles()
    vertices = [head.matrix_world @ vertex.co for vertex in mesh.vertices]
    return BVHTree.FromPolygons(vertices, [triangle.vertices for triangle in mesh.loop_triangles],
                                all_triangles=True)


def face_point(surface, angle, z, lift):
    # The two sides use mirrored angles on the subdivided head.
    outward = Vector((sin(angle), -cos(angle), 0))
    center = Vector((0, -0.54, z))
    hit, _, _, _ = surface.ray_cast(center + outward, -outward, 1.0)
    if hit is None:
        raise ValueError(f"No head surface at angle {angle:.3f}, height {z:.3f}")
    return hit + outward * lift


def face_patch(name, surface, center, size, relief, mat, segments, rings):
    angle, z = center
    width, height = size
    vertices = [face_point(surface, angle, z, relief(angle, z))]
    faces = [(0, 1 + index, 1 + (index + 1) % segments) for index in range(segments)]
    for ring in range(1, rings + 1):
        for index in range(segments):
            around = 2 * pi * index / segments
            theta = angle + width * ring / rings * cos(around)
            height_at_vertex = z + height * ring / rings * sin(around)
            vertices.append(face_point(surface, theta, height_at_vertex, relief(theta, height_at_vertex)))
        if ring > 1:
            for index in range(segments):
                inner = 1 + (ring - 2) * segments + index
                next_inner = 1 + (ring - 2) * segments + (index + 1) % segments
                faces.append((inner, inner + segments, next_inner + segments, next_inner))
    return mesh_part(name, vertices, faces, mat)


def oval_relief(center, size, rim, dome, under=None):
    def lift(angle, z):
        u = (angle - center[0]) / size[0]
        v = (z - center[1]) / size[1]
        base = under(angle, z) if under is not None else 0.0
        return base + rim + dome * max(0.0, 1.0 - u * u - v * v)
    return lift


def open_eye(surface, side, white, dark):
    # Move the eyes up and towards the cheeks to clear the older muzzle in profile.
    white_center, white_size = (side * 0.880, 1.275), (0.335, 0.108)
    pupil_center, pupil_size = (side * 0.847, 1.272), (0.226, 0.081)
    glint_center, glint_size = (side * 0.795, 1.305), (0.050, 0.020)
    white_relief = oval_relief(white_center, white_size, 0.0028, 0.009)
    pupil_relief = oval_relief(pupil_center, pupil_size, 0.0025, 0.005, white_relief)
    glint_relief = oval_relief(glint_center, glint_size, 0.0020, 0.002, pupil_relief)
    return [
        face_patch("EyeWhite", surface, white_center, white_size, white_relief, white, 24, 6),
        face_patch("Pupil", surface, pupil_center, pupil_size, pupil_relief, dark, 22, 5),
        face_patch("Sparkle", surface, glint_center, glint_size, glint_relief, white, 14, 3),
    ]


def build(name, scheme, split=False):
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    for m in list(bpy.data.meshes):
        bpy.data.meshes.remove(m)
    for mat in list(bpy.data.materials):
        bpy.data.materials.remove(mat)

    coat = material(f"Pony_{name}_Coat", scheme["coat"], roughness=0.68)
    muzzle = material(f"Pony_{name}_Muzzle", (0.98, 0.94, 0.88, 1.0), roughness=0.72)
    mane = material(f"Pony_{name}_Mane", scheme["accent"], roughness=0.58)
    saddle = material(f"Pony_{name}_Saddle", scheme["saddle"], roughness=0.52)
    trim = material(f"Pony_{name}_Trim", (0.98, 0.86, 0.44, 1.0), roughness=0.38, metallic=0.18)
    blush = material(f"Pony_{name}_Blush", scheme["blush"], roughness=0.75)
    hoof = material(f"Pony_{name}_Hoof", (0.28, 0.22, 0.20, 1.0), roughness=0.45)
    white = material("Pony_EyeWhite", (1.0, 1.0, 1.0, 1.0), roughness=0.22)
    dark = material("Pony_Eye", (0.04, 0.04, 0.07, 1.0), roughness=0.12)

    parts = []
    # 1. 圆润躯干 + 饱满臀部与胸口
    parts.append(sphere("Body", (0, 0.04, 0.70), (0.37, 0.54, 0.35), coat))
    parts.append(sphere("Chest", (0, -0.32, 0.74), (0.31, 0.26, 0.30), coat))
    parts.append(sphere("Rump", (0, 0.36, 0.72), (0.34, 0.28, 0.31), coat))

    # 2. 颈部 + 精致彩色颈部丝带围巾
    parts.append(sphere("Neck", (0, -0.36, 0.88), (0.27, 0.26, 0.38), coat, rot=(0.24, 0, 0)))
    bpy.ops.mesh.primitive_torus_add(
        major_radius=0.265, minor_radius=0.055,
        major_segments=32, minor_segments=14,
        location=(0, -0.35, 0.84), rotation=(0.32, 0, 0)
    )
    parts.append(finalize_part(bpy.context.object, saddle, 1))
    # 丝带前方金色小铃铛/徽扣
    parts.append(sphere("RibbonBell", (0, -0.60, 0.76), (0.068, 0.068, 0.068), trim, segments=20, rings=14, subsurf=1))

    # 3. 精致圆润小马鞍 + 金色鞍边
    parts.append(sphere("SaddlePad", (0, 0.06, 0.84), (0.39, 0.33, 0.23), saddle))
    parts.append(sphere("SaddleTrim", (0, 0.06, 0.82), (0.405, 0.345, 0.16), trim))

    # 4. Q版圆润头部 + 奶油口鼻 + 可爱腮红
    head_shell = sphere("Head", (0, -0.54, 1.20), (0.36, 0.33, 0.34), coat)
    parts.append(head_shell)
    parts.append(sphere("Muzzle", (0, -0.83, 1.07), (0.25, 0.19, 0.165), muzzle))
    for sx in (-1, 1):
        parts.append(sphere("Blush", (sx * 0.25, -0.76, 1.11), (0.085, 0.045, 0.055), blush, segments=18, rings=12, subsurf=1))

    # 5. 四肢与圆润小蹄子
    for x in (-0.23, 0.23):
        for y in (-0.30, 0.38):
            parts.append(rounded_limb("Leg", (x, y, 0.35), 0.125, 0.10, 0.56, coat))
            parts.append(sphere("Hoof", (x, y - 0.02, 0.085), (0.145, 0.16, 0.10), hoof, segments=22, rings=14, subsurf=1))

    # 6. 尖圆双耳（含内耳浅色）+ 亮眼
    for sx in (-1, 1):
        x = sx * 0.23
        parts.append(rounded_limb("EarOuter", (x, -0.50, 1.50), 0.115, 0.032, 0.28, coat, rot=(-0.12, sx * 0.18, 0)))
        parts.append(rounded_limb("EarInner", (x * 0.96, -0.535, 1.49), 0.072, 0.018, 0.21, muzzle, rot=(-0.12, sx * 0.18, 0)))
        if not split:
            parts.append(sphere("EyeWhite", (x * 1.14, -0.80, 1.24), (0.086, 0.042, 0.105), white, segments=20, rings=14, subsurf=1))
            parts.append(sphere("Pupil", (x * 1.15, -0.835, 1.24), (0.050, 0.028, 0.072), dark, segments=18, rings=12, subsurf=1))
            parts.append(sphere("Sparkle", (x * 1.15 - 0.018, -0.858, 1.275), (0.018, 0.014, 0.022), white, segments=14, rings=10, subsurf=0))

    # 7. 多簇波浪状蓬松鬃毛（刘海 + 颈背鬃毛）
    mane_clusters = [
        ((0.0, -0.72, 1.46), (0.17, 0.16, 0.12), (0.25, 0, 0)),
        ((0.08, -0.66, 1.49), (0.14, 0.15, 0.12), (0.15, 0.2, 0)),
        ((0.0, -0.52, 1.52), (0.21, 0.18, 0.14), (0.0, 0, 0)),
        ((0.0, -0.34, 1.45), (0.20, 0.19, 0.15), (-0.18, 0, 0)),
        ((0.0, -0.22, 1.30), (0.18, 0.17, 0.15), (-0.30, 0, 0)),
        ((0.0, -0.14, 1.12), (0.16, 0.16, 0.14), (-0.35, 0, 0)),
    ]
    for idx, (loc, scl, rot) in enumerate(mane_clusters):
        parts.append(sphere(f"Mane_{idx}", loc, scl, mane, rot=rot))

    # 8. 蓬松大弧度翘尾
    tail_clusters = [
        ((0.0, 0.56, 0.80), (0.14, 0.22, 0.15), (0.25, 0, 0)),
        ((0.0, 0.72, 0.92), (0.18, 0.19, 0.20), (0.45, 0, 0)),
        ((0.0, 0.82, 1.07), (0.16, 0.15, 0.18), (0.60, 0, 0)),
        ((0.0, 0.85, 0.78), (0.14, 0.15, 0.17), (-0.20, 0, 0)),
    ]
    for idx, (loc, scl, rot) in enumerate(tail_clusters):
        parts.append(sphere(f"Tail_{idx}", loc, scl, mane, rot=rot))

    if split:
        export_split(name, parts, head_shell, white, dark)
        return

    piece = join_parts(parts)
    piece.name = f"SM_Pony_{name}"
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)

    # 精确贴地 Z=0
    min_z = minimum_z([piece])
    for v in piece.data.vertices:
        v.co.z -= min_z
    export_mesh(piece, f"Pony_{name}")


def join_parts(parts):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in parts:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.convert(target="MESH")
    bpy.ops.object.join()
    return bpy.context.object


def minimum_z(parts):
    bpy.context.view_layer.update()
    return min((obj.matrix_world @ v.co).z for obj in parts for v in obj.data.vertices)


def export_mesh(piece, name):
    piece.data.update()
    bpy.ops.object.shade_smooth()
    target = OUTPUT / f"{name}.glb"
    bpy.ops.export_scene.gltf(
        filepath=str(target),
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_normals=True,
    )
    print(f"[M2-PONY] {name}: verts={len(piece.data.vertices)}, polys={len(piece.data.polygons)}")


def export_part(parts, name, origin):
    piece = join_parts(parts)
    piece.name = name
    piece.data.transform(Matrix.Translation(-origin) @ piece.matrix_world)
    piece.matrix_world = Matrix.Identity(4)
    export_mesh(piece, name)


def expression_line(name, points, radius, mat):
    curve = bpy.data.curves.new(name, "CURVE")
    curve.dimensions = "3D"
    curve.bevel_depth = radius
    curve.bevel_resolution = 3
    curve.use_fill_caps = True
    spline = curve.splines.new("BEZIER")
    spline.bezier_points.add(len(points) - 1)
    for point, coords in zip(spline.bezier_points, points):
        point.co = coords
        point.handle_left_type = "AUTO"
        point.handle_right_type = "AUTO"
    obj = bpy.data.objects.new(name, curve)
    bpy.context.collection.objects.link(obj)
    curve.materials.append(mat)
    return obj


def eyelid_ribbon(name, surface, start, end, height, radius, mat):
    # A surface ribbon gives the lid rounded ends without a tube
    # projecting away from the cheek in profile.
    steps = 24
    vertices = [face_point(surface, start, height(0.0), 0.003)]
    for step in range(1, steps):
        t = step / steps
        angle = start + (end - start) * t
        width = radius * sqrt(min(1.0, t * 10, (1.0 - t) * 10))
        for edge in (-1, 0, 1):
            vertices.append(face_point(surface, angle, height(t) + edge * width, 0.003 + (1 - abs(edge)) * 0.004))
    vertices.append(face_point(surface, end, height(1.0), 0.003))
    faces = [(0, 1, 2), (0, 2, 3)]
    for step in range(steps - 2):
        for edge in range(2):
            low = 1 + 3 * step + edge
            faces.append((low, low + 3, low + 4, low + 1))
    last = len(vertices) - 4
    faces += [(last, last + 3, last + 1), (last + 1, last + 3, last + 2)]
    if end < start:
        faces = [face[::-1] for face in faces]
    return mesh_part(name, vertices, faces, mat)


def expression_parts(dark, cloud, surface):
    parts = []
    inner, outer = (0.64, 1.185) if cloud else (0.56, 1.25)
    height, rise = (1.203, 0.038) if cloud else (1.230, 0.049)

    def eyelid(t):
        return height + rise * sin(pi * t) + 0.014 * t

    for side in (-1, 1):
        parts.append(eyelid_ribbon("ClosedEye", surface, side * inner, side * outer,
                                   eyelid, 0.0144 if cloud else 0.0145, dark))
    width = 0.115 if cloud else 0.150
    corner_depth, side_depth, center_depth = (-0.995, -1.003, -1.005) if cloud else (-0.978, -1.000, -0.998)
    parts.append(expression_line("Smile", [
        (-width, corner_depth, 1.047),
        (-width * 0.5, side_depth, 1.014),
        (0.0, center_depth, 1.004 if cloud else 0.990),
        (width * 0.5, side_depth, 1.014),
        (width, corner_depth, 1.047),
    ], 0.010 if cloud else 0.012, dark))
    return parts


def export_split(name, parts, head_shell, white, dark):
    ground = Vector((0.0, 0.0, minimum_z(parts)))
    head_origin = ground + HEAD_PIVOT
    body, head = [], []
    for part in parts:
        role = part.name.split(".")[0]
        if role in {"Head", "Muzzle", "Blush", "EarOuter", "EarInner"} or (
            role.startswith("Mane_") and role != "Mane_5"
        ):
            head.append(part)
        else:
            body.append(part)

    # All colours have the same eyes and head proportions.
    if name == next(iter(PALETTE)):
        surface = eye_surface(head_shell)
        neutral = [part for side in (-1, 1) for part in open_eye(surface, side, white, dark)]
        export_part(neutral, "Pony_Face_Neutral", head_origin)
        export_part(expression_parts(dark, True, surface), "Pony_Face_Cloud", head_origin)
        export_part(expression_parts(dark, False, surface), "Pony_Face_Happy", head_origin)
    export_part(head, f"Pony_{name}_Head", head_origin)
    export_part(body, f"Pony_{name}_Body", ground)


if __name__ == "__main__":
    split = "--split" in sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else False
    for name, scheme in PALETTE.items():
        build(name, scheme, split=split)
    print("[M2-PONY] Split ponies exported." if split else "[M2-PONY] Original ponies exported.")
