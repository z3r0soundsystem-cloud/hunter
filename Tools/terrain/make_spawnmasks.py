"""
Precompute the PCG spawn masks from the terrain masks.

The forest rules live here (easy to tweak, re-run, and diff) instead of inside
the PCG graph, which then only has to sample one channel per category.

Writes two RGBA PNGs at heightmap resolution:

  Terrain/Spawn_Trees.png
    R  conifers       forest density x conifer ratio
    G  broadleaf      forest density x (1 - conifer ratio)
    B  saplings       forest edges (partial density) and young growth in clearings
    A  dead wood      sparse fallen trunks and stumps inside the forest
  Terrain/Spawn_Ground.png
    R  forest undergrowth (ferns, nettles, roots, moss)
    G  meadow grass, flowers and scattered bushes
    B  riverbank plants (2-12 m from the water)
    A  rocks (rock mask, plus a few boulders scattered in the forest)

Everything is zero on the river (plus a buffer), on slopes over --max-slope
degrees and on bare rock (except the rock channel).

Usage:  python Tools/terrain/make_spawnmasks.py [--max-slope 40] [--river-buffer-m 3]
"""
import argparse
import json
import os

import numpy as np
from PIL import Image
from scipy import ndimage


def load(terrain, name):
    return np.asarray(Image.open(os.path.join(terrain, f"Mask_{name}.png")), dtype=np.float32) / 255.0


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def save_rgba(path, channels):
    rgba = np.stack([np.clip(c, 0, 1) for c in channels], axis=-1)
    Image.fromarray((rgba * 255.0 + 0.5).astype(np.uint8), mode="RGBA").save(path, optimize=True)


def main():
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    terrain = os.path.join(root, "Terrain")
    ap = argparse.ArgumentParser()
    ap.add_argument("--max-slope", type=float, default=40.0)
    ap.add_argument("--river-buffer-m", type=float, default=3.0)
    ap.add_argument("--seed", type=int, default=11)
    args = ap.parse_args()

    cfg = json.load(open(os.path.join(terrain, "terrain.json")))
    m_per_px = cfg["world_size_m"] / (cfg["resolution"] - 1)
    rng = np.random.default_rng(args.seed)

    forest = load(terrain, "ForestDensity")
    conifer = load(terrain, "ConiferRatio")
    meadow = load(terrain, "Meadow")
    rock = load(terrain, "Rock")
    slope = load(terrain, "Slope") * 90.0
    river = load(terrain, "River") > 0.5

    river_dist_m = ndimage.distance_transform_edt(~river) * m_per_px
    not_river = smoothstep(args.river_buffer_m, args.river_buffer_m + 2.0, river_dist_m)
    not_steep = 1.0 - smoothstep(args.max_slope - 5.0, args.max_slope, slope)
    not_rock = 1.0 - smoothstep(0.2, 0.5, rock)
    ok = not_river * not_steep * not_rock

    # Low-frequency noise (~60 m blobs) for clustering and patchiness
    def blobs(scale_m, seed_offset):
        r = np.random.default_rng(args.seed + seed_offset)
        n = r.random((forest.shape[0] // 64 + 2, forest.shape[1] // 64 + 2)).astype(np.float32)
        n = ndimage.zoom(n, 64, order=3)[: forest.shape[0], : forest.shape[1]]
        n = ndimage.gaussian_filter(n, sigma=scale_m / m_per_px / 4.0)
        return (n - n.min()) / (n.max() - n.min() + 1e-6)

    cluster = 0.55 + 0.45 * blobs(60.0, 1)

    trees = forest * ok * cluster
    conifers = trees * conifer
    broadleaf = trees * (1.0 - conifer)

    # Forest edges: where density is partial, or within ~25 m of a denser stand
    dense_near = ndimage.maximum_filter(forest, size=int(25.0 / m_per_px))
    edge = np.clip(dense_near - forest, 0.0, 1.0) * 1.5 + forest * (1.0 - forest) * 2.0
    saplings = np.clip(edge, 0.0, 1.0) * ok * (1.0 - meadow * 0.5)

    deadwood = forest * ok * (0.3 + 0.7 * blobs(120.0, 2))

    undergrowth = forest * ok * (0.4 + 0.6 * blobs(30.0, 3))
    meadow_grass = np.maximum(meadow, (1.0 - forest) * 0.5) * not_river * not_steep * not_rock
    bank = smoothstep(1.0, 2.0, river_dist_m) * (1.0 - smoothstep(8.0, 12.0, river_dist_m)) * not_steep
    # Rocks: the rock mask (normalised), plus scattered boulder fields in the forest
    rock_n = rock / max(rock.max(), 1e-6)
    boulder_fields = forest * 0.6 * smoothstep(0.7, 0.85, blobs(80.0, 4))
    rocks = np.maximum(rock_n, boulder_fields) * (1.0 - river)

    save_rgba(os.path.join(terrain, "Spawn_Trees.png"), [conifers, broadleaf, saplings, deadwood])
    save_rgba(os.path.join(terrain, "Spawn_Ground.png"), [undergrowth, meadow_grass, bank, rocks])
    for name, c in [("conifers", conifers), ("broadleaf", broadleaf), ("saplings", saplings), ("deadwood", deadwood),
                    ("undergrowth", undergrowth), ("meadow", meadow_grass), ("riverbank", bank), ("rocks", rocks)]:
        print(f"{name:12s} mean {c.mean():.3f}  cover>0.1 {100 * (c > 0.1).mean():5.1f}%")


if __name__ == "__main__":
    main()
