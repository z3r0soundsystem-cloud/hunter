"""
Build landscape paint-layer weightmaps from the terrain masks.

Reads Terrain/Mask_*.png and writes Terrain/Layer_<Name>.png (8-bit, same
resolution as the heightmap). At every pixel the five layers add up to 255,
which is what Unreal's weight-blended landscape layers expect.

  Mud         river mask dilated by --mud-m metres with a soft edge
  Rock        Mask_Rock (outside the mud)
  ForestFloor Mask_ForestDensity
  Grass       Mask_Meadow, plus open flat ground
  Dirt        open ground on steeper slopes (20-35 degrees blend)

Usage:  python Tools/terrain/make_weightmaps.py [--mud-m 6]
Needs numpy, scipy and pillow (same as generate_terrain.py).
"""
import argparse
import json
import os

import numpy as np
from PIL import Image
from scipy import ndimage

LAYERS = ["ForestFloor", "Grass", "Dirt", "Rock", "Mud"]


def load(terrain_dir, name):
    return np.asarray(Image.open(os.path.join(terrain_dir, f"Mask_{name}.png")), dtype=np.float32) / 255.0


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def main():
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    terrain = os.path.join(root, "Terrain")
    ap = argparse.ArgumentParser()
    ap.add_argument("--mud-m", type=float, default=6.0, help="how far mud reaches past the water edge, metres")
    args = ap.parse_args()

    cfg = json.load(open(os.path.join(terrain, "terrain.json")))
    metres_per_px = cfg["world_size_m"] / (cfg["resolution"] - 1)

    river = load(terrain, "River") > 0.5
    rock = load(terrain, "Rock")
    forest = load(terrain, "ForestDensity")
    meadow = load(terrain, "Meadow")
    slope_deg = load(terrain, "Slope") * 90.0

    # Mud: distance from the water edge, full strength inside, fading out over --mud-m metres.
    dist_m = ndimage.distance_transform_edt(~river) * metres_per_px
    mud = 1.0 - smoothstep(args.mud_m * 0.5, args.mud_m, dist_m)

    rock = rock * (1.0 - mud)
    rest = np.clip(1.0 - mud - rock, 0.0, 1.0)

    steep = smoothstep(20.0, 35.0, slope_deg)
    open_ground = 1.0 - forest
    w_forest = forest
    w_grass = np.maximum(meadow, open_ground * (1.0 - steep) * 0.6)
    w_dirt = open_ground * steep + 0.05
    total = w_forest + w_grass + w_dirt
    weights = {
        "ForestFloor": rest * w_forest / total,
        "Grass": rest * w_grass / total,
        "Dirt": rest * w_dirt / total,
        "Rock": rock,
        "Mud": mud,
    }

    # Quantise so the five layers sum to exactly 255 per pixel.
    stack = np.stack([weights[n] for n in LAYERS]) * 255.0
    q = np.floor(stack).astype(np.int32)
    short = 255 - q.sum(axis=0)
    frac_order = np.argsort(-(stack - q), axis=0)
    for k in range(len(LAYERS)):
        idx = frac_order[k]
        add = (short > k).astype(np.int32)
        np.put_along_axis(q, idx[None], np.take_along_axis(q, idx[None], 0) + add[None], 0)
    assert (q.sum(axis=0) == 255).all()

    for i, name in enumerate(LAYERS):
        out = os.path.join(terrain, f"Layer_{name}.png")
        Image.fromarray(q[i].astype(np.uint8), mode="L").save(out, optimize=True)
        print(f"{name:12s} mean {q[i].mean() / 2.55:5.1f}%  -> {os.path.relpath(out, root)}")


if __name__ == "__main__":
    main()
