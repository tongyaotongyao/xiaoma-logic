import json
import urllib.parse
import urllib.request

queries = [
    "stylized tree",
    "stylized cottage",
    "stylized well",
    "stylized wooden cart",
    "stylized hay bale",
    "stylized wooden fence",
]

for q in queries:
    url = (
        "https://api.sketchfab.com/v3/search?type=models&downloadable=true"
        "&licenses=cc0,by&sort_by=-likeCount&q=" + urllib.parse.quote(q)
    )
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    data = json.loads(urllib.request.urlopen(req, timeout=15).read())
    print(f"=== {q} ===")
    for m in data.get("results", [])[:5]:
        lic = m.get("license", {}).get("slug", "")
        print(
            f"  {m['uid']} | {m['name']} | faces={m.get('faceCount')} | "
            f"tex={m.get('textureCount')} | lic={lic}"
        )
