"""
Fetch the leaf / twig opacity maps that Poly Haven's glTF files leave out, and pack them
into the alpha channel of the matching diffuse texture.

Poly Haven's glTF exports point at JPG diffuse maps, which can't hold alpha, so foliage
imports with no cut-out (leaf cards render wrong). The separate "<part>_alpha" maps are
on the API; this script downloads them (2k PNG) and writes
  Downloads/polyhaven/<folder>/<id>/textures/<id>_<part>_diffalpha_2k.png
which Tools/unreal/import_assets.py then uses for the masked foliage materials.

Usage:  python Tools/assets/fetch_alpha_maps.py
"""
import json
import os
import subprocess

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(ROOT, "Downloads", "polyhaven")
CFG = json.load(open(os.path.join(ROOT, "Tools", "assets", "polyhaven_assets.json")))
RES = CFG.get("resolution", "2k")


def curl(url, dest=None):
    args = ["curl", "-sfL", "--retry", "6", "--retry-all-errors", "--retry-delay", "3", url]
    if dest:
        subprocess.run(args + ["-o", dest], check=True)
        return None
    return subprocess.run(args, check=True, capture_output=True).stdout


def main():
    written = 0
    for folder, ids in CFG["models"].items():
        for asset_id in ids:
            tex_dir = os.path.join(SRC, folder, asset_id, "textures")
            if not os.path.isdir(tex_dir):
                continue
            files = json.loads(curl(f"https://api.polyhaven.com/files/{asset_id}"))
            for key, maps in files.items():
                if not key.endswith("alpha") or not isinstance(maps, dict) or RES not in maps:
                    continue
                part = key[: -len("alpha")]  # e.g. "leaves_" or "" for single-material assets
                diff = os.path.join(tex_dir, f"{asset_id}_{part}diff_{RES}.jpg")
                if not os.path.exists(diff):
                    print(f"{asset_id}: no {os.path.basename(diff)}, skipping {key}")
                    continue
                url = maps[RES].get("png", maps[RES].get("jpg", {})).get("url")
                alpha_path = os.path.join(tex_dir, os.path.basename(url))
                if not os.path.exists(alpha_path):
                    curl(url, alpha_path)
                out = os.path.join(tex_dir, f"{asset_id}_{part}diffalpha_{RES}.png")
                rgb = Image.open(diff).convert("RGB")
                a = Image.open(alpha_path).convert("L").resize(rgb.size)
                rgb.putalpha(a)
                rgb.save(out, optimize=True)
                written += 1
                print(f"{folder}/{asset_id}: {os.path.basename(out)}")
    print(f"{written} diffuse+alpha textures written")


if __name__ == "__main__":
    main()
