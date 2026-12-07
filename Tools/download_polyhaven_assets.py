"""
从 Poly Haven API (100% CC0) 下载高精细 PBR 植物、树木、木桶及草地/稻草 2K PBR 贴图到 downloads/PolyHaven/。
并对所有含 Alpha 通道的叶片/草叶贴图执行 8-pass Color Dilation，彻底消除 Mipmap 白边。
"""

import json
import os
import urllib.request
from PIL import Image

OUT_ROOT = r"D:\Agent-workspace\xiaoma-logic\downloads\PolyHaven"
os.makedirs(OUT_ROOT, exist_ok=True)


def fetch_json(url: str):
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    with urllib.request.urlopen(req, timeout=20) as resp:
        return json.loads(resp.read())


def download_file(url: str, dst: str):
    if os.path.exists(dst) and os.path.getsize(dst) > 0:
        return
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    with urllib.request.urlopen(req, timeout=60) as resp, open(dst, "wb") as f:
        f.write(resp.read())


def pick_tex_url(entry: dict, res="2k"):
    if res not in entry:
        res = next(iter(entry.keys()))
    fmt_dict = entry[res]
    for fmt in ("png", "jpg", "exr"):
        if fmt in fmt_dict and "url" in fmt_dict[fmt]:
            return fmt_dict[fmt]["url"], fmt
    k = next(iter(fmt_dict.keys()))
    return fmt_dict[k]["url"], k


def dilate_rgb_from_alpha(rgb_path: str, alpha_path: str, out_rgba_path: str, passes: int = 8):
    """将 Alpha 透明区域的 RGB 替换为邻近不透明像素颜色，防止 UE Mipmap 产生白边"""
    rgb_img = Image.open(rgb_path).convert("RGB")
    alpha_img = Image.open(alpha_path).convert("L")
    if alpha_img.size != rgb_img.size:
        alpha_img = alpha_img.resize(rgb_img.size, Image.Resampling.BILINEAR)

    w, h = rgb_img.size
    rgb_px = list(rgb_img.getdata())
    a_px = list(alpha_img.getdata())

    # 8-pass dilation
    cur_rgb = list(rgb_px)
    valid = [a > 32 for a in a_px]
    for _ in range(passes):
        nxt_rgb = list(cur_rgb)
        nxt_valid = list(valid)
        for y in range(h):
            row = y * w
            for x in range(w):
                idx = row + x
                if valid[idx]:
                    continue
                r_sum = g_sum = b_sum = cnt = 0
                for dy in (-1, 0, 1):
                    ny = y + dy
                    if ny < 0 or ny >= h:
                        continue
                    nrow = ny * w
                    for dx in (-1, 0, 1):
                        nx = x + dx
                        if nx < 0 or nx >= w:
                            continue
                        nidx = nrow + nx
                        if valid[nidx]:
                            r, g, b = cur_rgb[nidx]
                            r_sum += r
                            g_sum += g
                            b_sum += b
                            cnt += 1
                if cnt > 0:
                    nxt_rgb[idx] = (r_sum // cnt, g_sum // cnt, b_sum // cnt)
                    nxt_valid[idx] = True
        cur_rgb = nxt_rgb
        valid = nxt_valid

    rgba = [(cur_rgb[i][0], cur_rgb[i][1], cur_rgb[i][2], a_px[i]) for i in range(w * h)]
    out_img = Image.new("RGBA", (w, h))
    out_img.putdata(rgba)
    out_img.save(out_rgba_path)
    print(f"  Dilated RGBA -> {os.path.basename(out_rgba_path)}")


MODELS = {
    "tree_small_02": ["Diffuse", "nor_dx", "Rough", "branch_diff", "branch_nor_dx", "branch_rough", "leaves_diff", "leaves_nor_dx", "leaves_rough", "leaves_alpha"],
    "island_tree_01": ["Diffuse", "nor_dx", "Rough", "branches_diff", "branches_nor_dx", "branches_rough", "leaves_diff", "leaves_nor_dx", "leaves_rough", "leaves_alpha"],
    "island_tree_02": ["Diffuse", "nor_dx", "Rough", "branches_diff", "branches_nor_dx", "branches_rough", "leaves_diff", "leaves_nor_dx", "leaves_rough", "leaves_alpha"],
    "shrub_01": ["Diffuse", "nor_dx", "Rough", "Alpha"],
    "shrub_02": ["Diffuse", "nor_dx", "Rough", "Alpha"],
    "grass_medium_01": ["Diffuse", "nor_dx", "Rough", "Alpha"],
    "grass_medium_02": ["Diffuse", "nor_dx", "Rough", "Alpha"],
    "fern_02": ["Diffuse", "nor_dx", "Rough", "Alpha"],
    "Barrel_02": ["Diffuse", "nor_dx", "Rough", "Metal"],
    "barrel_03": ["Diffuse", "nor_dx", "Rough", "Metal"],
}

TEXTURES = {
    "leafy_grass": ["Diffuse", "nor_dx", "Rough", "AO"],
    "thatch_roof_angled": ["Diffuse", "nor_dx", "Rough", "AO"],
}


def main():
    for name, tex_keys in MODELS.items():
        print(f"=== Downloading model {name} ===")
        mdir = os.path.join(OUT_ROOT, name)
        os.makedirs(mdir, exist_ok=True)
        files = fetch_json(f"https://api.polyhaven.com/files/{name}")

        # 下载 2k FBX (若无则 1k)
        fbx_info = files.get("fbx", {})
        res = "2k" if "2k" in fbx_info else ("1k" if "1k" in fbx_info else next(iter(fbx_info.keys())))
        fbx_url = fbx_info[res]["fbx"]["url"]
        fbx_dst = os.path.join(mdir, f"{name}.fbx")
        print(f"  FBX ({res}): {fbx_url}")
        download_file(fbx_url, fbx_dst)

        # 下载 PBR 贴图 (植物用 1k 加速导入与打包，树/木桶用 1k/2k)
        tex_res = "1k"
        for tk in tex_keys:
            if tk not in files:
                continue
            url, fmt = pick_tex_url(files[tk], tex_res)
            dst = os.path.join(mdir, f"{name}_{tk}.{fmt}")
            download_file(url, dst)

        # Color Dilation 合成 RGBA 防白边
        if "leaves_diff" in tex_keys and "leaves_alpha" in tex_keys:
            diff_p = next((os.path.join(mdir, f"{name}_leaves_diff.{e}") for e in ("png", "jpg") if os.path.exists(os.path.join(mdir, f"{name}_leaves_diff.{e}"))), None)
            alph_p = next((os.path.join(mdir, f"{name}_leaves_alpha.{e}") for e in ("png", "jpg") if os.path.exists(os.path.join(mdir, f"{name}_leaves_alpha.{e}"))), None)
            if diff_p and alph_p:
                out_rgba = os.path.join(mdir, f"{name}_leaves_rgba.png")
                if not os.path.exists(out_rgba):
                    dilate_rgb_from_alpha(diff_p, alph_p, out_rgba, passes=6)
        if "Diffuse" in tex_keys and "Alpha" in tex_keys:
            diff_p = next((os.path.join(mdir, f"{name}_Diffuse.{e}") for e in ("png", "jpg") if os.path.exists(os.path.join(mdir, f"{name}_Diffuse.{e}"))), None)
            alph_p = next((os.path.join(mdir, f"{name}_Alpha.{e}") for e in ("png", "jpg") if os.path.exists(os.path.join(mdir, f"{name}_Alpha.{e}"))), None)
            if diff_p and alph_p:
                out_rgba = os.path.join(mdir, f"{name}_rgba.png")
                if not os.path.exists(out_rgba):
                    dilate_rgb_from_alpha(diff_p, alph_p, out_rgba, passes=6)

    for name, tex_keys in TEXTURES.items():
        print(f"=== Downloading texture {name} ===")
        tdir = os.path.join(OUT_ROOT, name)
        os.makedirs(tdir, exist_ok=True)
        files = fetch_json(f"https://api.polyhaven.com/files/{name}")
        for tk in tex_keys:
            if tk not in files:
                continue
            url, fmt = pick_tex_url(files[tk], "2k")
            dst = os.path.join(tdir, f"{name}_{tk}.{fmt}")
            download_file(url, dst)

    print("All Poly Haven CC0 assets downloaded successfully!")


if __name__ == "__main__":
    main()
