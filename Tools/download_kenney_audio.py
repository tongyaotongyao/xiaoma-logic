import os
import re
import urllib.request
import zipfile

HDR = {"User-Agent": "Mozilla/5.0"}
OUT_DIR = r"D:\Agent-workspace\xiaoma-logic\downloads\Audio"
os.makedirs(OUT_DIR, exist_ok=True)


def find_kenney_zip(slug: str):
    url = f"https://kenney.nl/assets/{slug}"
    html = urllib.request.urlopen(urllib.request.Request(url, headers=HDR), timeout=20).read().decode("utf-8", "ignore")
    # Kenney's download modal/button contains /media/pages/assets/.../*.zip or data-url
    matches = re.findall(r'https?://[^\s"\'<>]+\.zip|["\'](/[^"\']+\.zip)["\']', html)
    for m in matches:
        link = m if m.startswith("http") else "https://kenney.nl" + m
        if "kenney" in link.lower() or slug.split("-")[0] in link.lower():
            return link
    # fallback: check /download
    matches2 = re.findall(r'media/pages/assets/[^\s"\'<>]+\.zip', html)
    if matches2:
        return "https://kenney.nl/" + matches2[0]
    return None


for slug in ("interface-sounds", "rpg-audio", "impact-sounds"):
    zurl = find_kenney_zip(slug)
    print(slug, "->", zurl)
    if zurl:
        zpath = os.path.join(OUT_DIR, f"kenney_{slug}.zip")
        if not os.path.exists(zpath):
            req = urllib.request.Request(zurl, headers=HDR)
            with urllib.request.urlopen(req, timeout=60) as r, open(zpath, "wb") as f:
                f.write(r.read())
        edir = os.path.join(OUT_DIR, slug)
        os.makedirs(edir, exist_ok=True)
        with zipfile.ZipFile(zpath) as zf:
            zf.extractall(edir)
        ogg_cnt = sum(1 for _, _, fs in os.walk(edir) for fn in fs if fn.endswith((".ogg", ".wav")))
        print(f"  Extracted {ogg_cnt} audio files to {edir}")
