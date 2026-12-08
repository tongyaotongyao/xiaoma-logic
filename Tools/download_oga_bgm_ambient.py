import os
import re
import urllib.request
import zipfile
import io

HDR = {"User-Agent": "Mozilla/5.0"}
OUT_DIR = r"D:\Agent-workspace\xiaoma-logic\downloads\Audio"
os.makedirs(OUT_DIR, exist_ok=True)


def fetch(url: str) -> bytes:
    return urllib.request.urlopen(urllib.request.Request(url, headers=HDR), timeout=30).read()


# 1. OpenGameArt CC0 Bird Ambience
for slug in ("ambient-bird-sounds", "forest-ambience", "town-theme-rpg", "cozy-town", "happy-tune"):
    try:
        html = fetch(f"https://opengameart.org/content/{slug}").decode("utf-8", "ignore")
        lic = re.findall(r'creativecommons\.org/(?:publicdomain/zero|licenses/[^"\']+)', html)
        files = re.findall(r'https://opengameart\.org/sites/default/files/[^"\'\s<>]+\.(?:ogg|wav|mp3|zip)', html)
        print(f"OGA {slug} | lic={lic[:1]} | files={files[:3]}")
        for f_url in files[:2]:
            fn = os.path.basename(f_url)
            dst = os.path.join(OUT_DIR, fn)
            if not os.path.exists(dst):
                with open(dst, "wb") as f:
                    f.write(fetch(f_url))
                print("  Downloaded:", dst)
    except Exception as e:
        print(f"OGA {slug} ERR:", e)

# 2. Extract 1 cozy lo-fi/chill CC0 track from zuujis-cc0/opengameart-music-19 as backup
try:
    zdata = fetch("https://github.com/zuujis-cc0/opengameart-music-19/archive/refs/heads/main.zip")
    zf = zipfile.ZipFile(io.BytesIO(zdata))
    for name in zf.namelist():
        if "First Snow" in name and name.endswith(".ogg"):
            dst = os.path.join(OUT_DIR, "HoliznaCC0_First_Snow.ogg")
            with open(dst, "wb") as f:
                f.write(zf.read(name))
            print("Extracted CC0 BGM:", dst)
            break
except Exception as e:
    print("BGM zip ERR:", e)
