"""
Download the forest's Poly Haven assets (all CC0) into Downloads/polyhaven/ (gitignored).

  models    glTF + its .bin and textures, at the resolution in polyhaven_assets.json
  textures  BaseColor (diff), Normal (nor_gl), Roughness (rough) as JPG/PNG

Also writes Downloads/polyhaven/credits.json (name, authors, URL, license) used
to update CREDITS.md. Existing files are skipped, so re-running resumes.

Usage:  python Tools/assets/download_polyhaven.py [--only fern_02,rock_07]
Uses curl (no Python SSL setup needed).
"""
import argparse
import json
import os
import subprocess

API = "https://api.polyhaven.com"
UA = "ForestHunt-asset-fetch"
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "Downloads", "polyhaven")


def curl_json(url):
    return json.loads(subprocess.check_output(["curl", "-sSfL", "-A", UA, url]))


def fetch(url, dest, size=None):
    if os.path.exists(dest) and (size is None or os.path.getsize(dest) == size):
        return False
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    subprocess.check_call(["curl", "-sSfL", "--retry", "6", "--retry-all-errors", "--retry-delay", "3", "-A", UA, "-o", dest + ".part", url])
    os.replace(dest + ".part", dest)
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default="")
    args = ap.parse_args()
    only = set(filter(None, args.only.split(",")))

    cfg = json.load(open(os.path.join(os.path.dirname(__file__), "polyhaven_assets.json")))
    res = cfg["resolution"]
    catalogue = {**curl_json(f"{API}/assets?t=models"), **curl_json(f"{API}/assets?t=textures")}
    credits = {}

    jobs = [(m, "models", folder) for folder, ids in cfg["models"].items() for m in ids]
    jobs += [(t, "textures", "Textures") for t in cfg["textures"]]
    for asset_id, kind, folder in jobs:
        if only and asset_id not in only:
            continue
        files = curl_json(f"{API}/files/{asset_id}")
        dest_dir = os.path.join(OUT, folder, asset_id)
        got = 0
        if kind == "models":
            g = files["gltf"][res]["gltf"]
            got += fetch(g["url"], os.path.join(dest_dir, os.path.basename(g["url"])), g["size"])
            for rel, inc in g.get("include", {}).items():
                got += fetch(inc["url"], os.path.join(dest_dir, rel), inc["size"])
        else:
            for src, suffix in (("Diffuse", "BaseColor"), ("nor_gl", "Normal"), ("Rough", "Roughness")):
                if src not in files or res not in files[src]:
                    continue
                d = files[src][res]
                f = d.get("jpg") or d.get("png")
                ext = os.path.splitext(f["url"])[1]
                got += fetch(f["url"], os.path.join(dest_dir, f"{asset_id}_{suffix}{ext}"), f["size"])
        info = catalogue[asset_id]
        credits[asset_id] = {
            "name": info["name"],
            "authors": sorted(info.get("authors", {}).keys()),
            "url": f"https://polyhaven.com/a/{asset_id}",
            "license": "CC0 1.0",
            "folder": folder,
            "kind": kind,
        }
        print(f"{asset_id:26s} {kind:8s} {'downloaded' if got else 'up to date'}", flush=True)

    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, "credits.json")
    old = json.load(open(path)) if os.path.exists(path) else {}
    old.update(credits)
    json.dump(old, open(path, "w"), indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
