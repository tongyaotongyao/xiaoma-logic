import os
from PIL import Image

SRC_DIR = r"D:\Agent-workspace\xiaoma-logic\downloads\Quaternius\Stylized_Nature_MegaKit\Textures"
OUT_DIR = r"D:\Agent-workspace\xiaoma-logic\Previews\CleanedTex"
os.makedirs(OUT_DIR, exist_ok=True)

TARGETS = [
    "Leaves.png",
    "Flowers.png",
    "Grass.png",
    "Leaves_NormalTree.png",
    "Leaves_NormalTree_C.png",
]


def dilate_png(src_path: str, dst_path: str, passes: int = 8):
    img = Image.open(src_path).convert("RGBA")
    w, h = img.size
    px = list(img.getdata())
    valid = [p[3] > 28 for p in px]
    cur = [(p[0], p[1], p[2]) for p in px]
    alphas = [p[3] for p in px]

    for _ in range(passes):
        nxt = list(cur)
        nxt_valid = list(valid)
        for y in range(h):
            row = y * w
            for x in range(w):
                idx = row + x
                if valid[idx]:
                    continue
                rs = gs = bs = cnt = 0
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
                            r, g, b = cur[nidx]
                            rs += r
                            gs += g
                            bs += b
                            cnt += 1
                if cnt > 0:
                    nxt[idx] = (rs // cnt, gs // cnt, bs // cnt)
                    nxt_valid[idx] = True
        cur = nxt
        valid = nxt_valid

    out_px = [(cur[i][0], cur[i][1], cur[i][2], alphas[i]) for i in range(w * h)]
    out_img = Image.new("RGBA", (w, h))
    out_img.putdata(out_px)
    out_img.save(dst_path)
    print("Dilated:", dst_path)


for fn in TARGETS:
    src = os.path.join(SRC_DIR, fn)
    if os.path.exists(src):
        dilate_png(src, os.path.join(OUT_DIR, fn), passes=8)
