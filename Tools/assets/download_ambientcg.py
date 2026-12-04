"""
Download CC0 texture sets from ambientCG (2K JPG) into Downloads/ambientcg/Textures/<id>/
as <id>_BaseColor.jpg, <id>_Normal.jpg (OpenGL) and <id>_Roughness.jpg, the same layout
download_polyhaven.py uses, and add each set to CREDITS.md.

Usage:  python Tools/assets/download_ambientcg.py [Grass004 ...]
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "Downloads", "ambientcg", "Textures")
CREDITS_MD = os.path.join(ROOT, "CREDITS.md")
DEFAULT = ["Grass004"]
MAPS = {"Color": "BaseColor", "NormalGL": "Normal", "Roughness": "Roughness"}


def curl(url, dest=None):
    args = ["curl", "-sfL", "--retry", "6", "--retry-all-errors", "--retry-delay", "3", url]
    if dest:
        subprocess.run(args + ["-o", dest], check=True)
        return None
    return subprocess.run(args, check=True, capture_output=True).stdout


def fetch(asset_id):
    dest = os.path.join(OUT, asset_id)
    if all(os.path.exists(os.path.join(dest, f"{asset_id}_{k}.jpg")) for k in MAPS.values()):
        return "up to date"
    url = f"https://ambientcg.com/get?file={asset_id}_2K-JPG.zip"
    os.makedirs(dest, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        z = os.path.join(tmp, "a.zip")
        curl(url, z)
        with zipfile.ZipFile(z) as zf:
            for name in zf.namelist():
                stem, ext = os.path.splitext(os.path.basename(name))
                kind = stem.rsplit("_", 1)[-1]
                if ext.lower() == ".jpg" and kind in MAPS:  # only the maps we use; nothing is executed
                    with zf.open(name) as src, open(os.path.join(dest, f"{asset_id}_{MAPS[kind]}.jpg"), "wb") as dst:
                        shutil.copyfileobj(src, dst)
    return "downloaded"


def credit(asset_id):
    row = (f"| {asset_id} | ambientCG (Lennart Demes) | [ambientCG](https://ambientcg.com/view?id={asset_id}) "
           f"| CC0 1.0 | `Content/Forest/Textures/{asset_id}` |")
    text = open(CREDITS_MD).read()
    if f"ambientcg.com/view?id={asset_id})" not in text:
        open(CREDITS_MD, "w").write(text.rstrip("\n") + "\n" + row + "\n")


def main():
    for asset_id in sys.argv[1:] or DEFAULT:
        print(f"{asset_id}: {fetch(asset_id)}")
        credit(asset_id)


if __name__ == "__main__":
    main()
