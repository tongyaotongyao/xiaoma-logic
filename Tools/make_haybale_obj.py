"""
生成带平滑 UV 与更高分段数 (40x24) 的圆角干草垛 OBJ 模型，供贴合 Poly Haven thatch_roof_angled 2K PBR 稻草贴图。
"""

import math
import os

os.makedirs(r"D:\Agent-workspace\xiaoma-logic\downloads\Generated", exist_ok=True)
OUT_OBJ = r"D:\Agent-workspace\xiaoma-logic\downloads\Generated\HayBale.obj"

verts = []
uvs = []
faces_hay = []
faces_rope = []


def add_rounded_box_uv(hx, hy, hz, cx, cy, cz, u_steps=36, v_steps=20, uv_scale=2.0):
    ring = []
    for iv in range(v_steps + 1):
        phi = -math.pi * 0.5 + math.pi * (iv / v_steps)
        v_coord = (iv / v_steps) * uv_scale
        row = []
        for iu in range(u_steps + 1):
            theta = 2.0 * math.pi * (iu / u_steps)
            u_coord = (iu / u_steps) * uv_scale * 2.0
            sx = math.cos(phi) * math.cos(theta)
            sy = math.cos(phi) * math.sin(theta)
            sz = math.sin(phi)
            p = 0.32
            bx = math.copysign(abs(sx) ** p, sx) * hx
            by = math.copysign(abs(sy) ** p, sy) * hy
            bz = math.copysign(abs(sz) ** p, sz) * hz
            verts.append((cx + bx, cy + by, cz + hz + bz))
            uvs.append((u_coord, v_coord))
            row.append(len(verts))
        ring.append(row)

    out_faces = []
    for iv in range(v_steps):
        for iu in range(u_steps):
            a = ring[iv][iu]
            b = ring[iv][iu + 1]
            c = ring[iv + 1][iu + 1]
            d = ring[iv + 1][iu]
            out_faces.append((a, b, c, d))
    return out_faces


faces_hay.extend(add_rounded_box_uv(0.55, 0.36, 0.28, 0.0, 0.0, 0.0, 36, 20, 1.5))
faces_rope.extend(add_rounded_box_uv(0.032, 0.372, 0.292, -0.26, 0.0, -0.012, 16, 12, 1.0))
faces_rope.extend(add_rounded_box_uv(0.032, 0.372, 0.292, 0.26, 0.0, -0.012, 16, 12, 1.0))

with open(OUT_OBJ, "w", encoding="utf-8") as f:
    f.write("# High-Detail UV HayBale\n")
    for x, y, z in verts:
        f.write(f"v {x:.5f} {y:.5f} {z:.5f}\n")
    for u, v in uvs:
        f.write(f"vt {u:.5f} {v:.5f}\n")
    f.write("usemtl HayStraw\n")
    for a, b, c, d in faces_hay:
        f.write(f"f {a}/{a} {b}/{b} {c}/{c} {d}/{d}\n")
    f.write("usemtl HayRope\n")
    for a, b, c, d in faces_rope:
        f.write(f"f {a}/{a} {b}/{b} {c}/{c} {d}/{d}\n")

print("Generated UV HayBale:", OUT_OBJ, "verts:", len(verts))
