"""
Write the small masks the game reads at runtime (UHuntWorldSubsystem):

  Content/ForestHunt/Data/HuntMasks.bin
    "FHM1", int32 size, then size*size bytes of meadow (Spawn_Ground G) and size*size bytes of
    forest density (Mask_ForestDensity), row 0 = -Y edge, column 0 = -X edge, like the heightmap.

The deer spawner uses the meadow mask to place herds; deer sight uses forest density as cover.
At 512 px a pixel is about 7.9 m, plenty for both.

Usage:  python Tools/terrain/make_gameplay_masks.py [--size 512]
"""
import argparse
import os
import struct

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--size", type=int, default=512)
    a = ap.parse_args()
    terrain = os.path.join(ROOT, "Terrain")
    meadow = Image.open(os.path.join(terrain, "Spawn_Ground.png")).getchannel("G")
    forest = Image.open(os.path.join(terrain, "Mask_ForestDensity.png")).convert("L")
    m = np.asarray(meadow.resize((a.size, a.size), Image.BILINEAR), dtype=np.uint8)
    f = np.asarray(forest.resize((a.size, a.size), Image.BILINEAR), dtype=np.uint8)
    out = os.path.join(ROOT, "Content", "ForestHunt", "Data", "HuntMasks.bin")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "wb") as fh:
        fh.write(b"FHM1" + struct.pack("<i", a.size) + m.tobytes() + f.tobytes())
    print(f"wrote {out}: {a.size}x{a.size}, meadow mean {m.mean() / 255:.2f}, forest mean {f.mean() / 255:.2f}")


if __name__ == "__main__":
    main()
