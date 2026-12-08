import re
import urllib.request

HDR = {"User-Agent": "Mozilla/5.0"}

for page in ("interface-sounds", "rpg-audio", "impact-sounds"):
    try:
        html = urllib.request.urlopen(
            urllib.request.Request(f"https://kenney.nl/assets/{page}", headers=HDR),
            timeout=15,
        ).read().decode("utf-8", "ignore")
        zips = re.findall(r'https://[^\s"\'<>]+\.zip', html)
        print(f"Kenney {page}:", zips[:3])
    except Exception as e:
        print(f"Kenney {page} ERR:", e)

for q in ("forest+birds+wind+ambience", "pastoral+village+loop", "happy+farm+loop"):
    try:
        url = f"https://opengameart.org/art-search-advanced?keys={q}&field_art_type_tid[]=12&field_art_licenses_tid[]=4"
        html = urllib.request.urlopen(urllib.request.Request(url, headers=HDR), timeout=15).read().decode("utf-8", "ignore")
        nodes = list(dict.fromkeys(re.findall(r'href="(/content/[^"]+)"', html)))
        print(f"OGA {q}:", nodes[:5])
        for node in nodes[:2]:
            phtml = urllib.request.urlopen(urllib.request.Request(f"https://opengameart.org{node}", headers=HDR), timeout=15).read().decode("utf-8", "ignore")
            files = re.findall(r'https://opengameart\.org/sites/default/files/[^\s"\'<>]+\.(?:ogg|wav|mp3|zip)', phtml)
            print(f"  {node} ->", files[:4])
    except Exception as e:
        print(f"OGA {q} ERR:", e)
