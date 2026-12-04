#!/usr/bin/env python3
"""
Generate a realistic 4 x 4 km forest terrain for Unreal Engine Landscape import.

Pipeline
  1. Base shape at coarse resolution: broad fBm hills + domain-warped ridged
     mountains in one region + a regional tilt so water drains off one edge.
  2. Erosion: implicit stream-power fluvial incision (Braun & Willett 2013)
     on a depression-filled surface, alternated with thermal (talus) erosion.
     This carves connected valley networks instead of noise bumps.
  3. Upsample to the landscape resolution, add metre-scale detail.
  4. Extract the main river from flow accumulation, carve its channel, and
     export its centreline as a spline (for the Unreal Water plugin).
  5. Export masks used by PCG / landscape layers: slope, rock, forest density,
     conifer ratio, meadows, river.

Outputs go to <out>/ (default: Terrain/):
  Heightmap.png        16-bit greyscale, 4033 x 4033 (1 m per pixel)
  Mask_*.png           8-bit greyscale masks, same resolution
  RiverSpline.csv      river centreline in Unreal world units (cm)
  terrain.json         import settings (scale, Z offset, sizes, seed)
  Preview.png          shaded overview map, 1024 px

Usage
  python generate_terrain.py --seed 7
  python generate_terrain.py --size 2017 --quick     # fast low-res test
Requires: numpy, scipy, pillow
"""
from __future__ import annotations

import argparse
import heapq
import json
import math
import time
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

# Valid Unreal landscape sizes (vertices per side) for 63-quad sections, 2x2 per component
VALID_SIZES = {1009: (8, 2), 2017: (16, 2), 4033: (32, 2), 8129: (64, 2)}
SECTION_QUADS = 63

D8 = [(-1, -1), (-1, 0), (-1, 1), (0, -1), (0, 1), (1, -1), (1, 0), (1, 1)]
D8_DIST = np.array([math.hypot(dy, dx) for dy, dx in D8])


def log(msg: str) -> None:
    print(f"[{time.strftime('%H:%M:%S')}] {msg}", flush=True)


# --------------------------------------------------------------------------- noise
def lattice_noise(shape, cells, rng, warp=None):
    """Smooth noise: random lattice sampled with cubic splines. Range ~[-1, 1]."""
    h, w = shape
    grid = rng.standard_normal((cells + 4, cells + 4))
    grid = ndimage.spline_filter(grid, order=3)
    ys = np.linspace(1.5, cells + 1.5, h)
    xs = np.linspace(1.5, cells + 1.5, w)
    Y, X = np.meshgrid(ys, xs, indexing="ij")
    if warp is not None:
        Y = Y + warp[0] * cells
        X = X + warp[1] * cells
    out = ndimage.map_coordinates(grid, [Y, X], order=3, mode="mirror", prefilter=False)
    return out / 1.2


def fbm(shape, base_cells, octaves, rng, gain=0.5, lacunarity=2.0, warp=None, ridged=False):
    total = np.zeros(shape)
    amp, cells, norm = 1.0, base_cells, 0.0
    for _ in range(octaves):
        n = lattice_noise(shape, max(1, int(round(cells))), rng, warp)
        if ridged:
            n = 1.0 - np.abs(n)
            n = n * n
        total += amp * n
        norm += amp
        amp *= gain
        cells *= lacunarity
    return total / norm


def normalize(a):
    lo, hi = a.min(), a.max()
    return (a - lo) / (hi - lo + 1e-12)


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


# --------------------------------------------------------------------------- hydrology
def priority_flood(h, eps=1e-6):
    """Fill depressions so every cell drains to the map edge (epsilon fill)."""
    rows, cols = h.shape
    filled = h.copy()
    closed = np.zeros(h.shape, bool)
    heap = []
    for r in range(rows):
        for c in (0, cols - 1):
            heapq.heappush(heap, (filled[r, c], r, c))
            closed[r, c] = True
    for c in range(1, cols - 1):
        for r in (0, rows - 1):
            heapq.heappush(heap, (filled[r, c], r, c))
            closed[r, c] = True
    flat = filled.ravel()
    closed_f = closed.ravel()
    push, pop = heapq.heappush, heapq.heappop
    while heap:
        z, r, c = pop(heap)
        for dy, dx in D8:
            rr, cc = r + dy, c + dx
            if 0 <= rr < rows and 0 <= cc < cols:
                i = rr * cols + cc
                if not closed_f[i]:
                    closed_f[i] = True
                    if flat[i] <= z:
                        flat[i] = z + eps
                    push(heap, (flat[i], rr, cc))
    return filled


def d8_receivers(h, cell):
    """Steepest-descent receiver index and distance for each cell (self if outlet)."""
    rows, cols = h.shape
    pad = np.pad(h, 1, mode="edge")
    best_slope = np.zeros(h.shape)
    rec = np.arange(h.size).reshape(h.shape)
    dist = np.full(h.shape, cell)
    rr, cc = np.indices(h.shape)
    for k, (dy, dx) in enumerate(D8):
        nb = pad[1 + dy:1 + dy + rows, 1 + dx:1 + dx + cols]
        d = D8_DIST[k] * cell
        s = (h - nb) / d
        valid = (rr + dy >= 0) & (rr + dy < rows) & (cc + dx >= 0) & (cc + dx < cols)
        better = valid & (s > best_slope)
        best_slope[better] = s[better]
        rec[better] = ((rr + dy) * cols + (cc + dx))[better]
        dist[better] = d
    return rec.ravel(), dist.ravel()


def flow_accumulation(h, rec, cell_area):
    order = np.argsort(h.ravel())[::-1]  # high to low
    acc = np.full(h.size, cell_area)
    for i in order:
        r = rec[i]
        if r != i:
            acc[r] += acc[i]
    return acc, order


def stream_power(h, cell, iterations, k, m, dt, rng):
    """Implicit stream-power incision + thermal erosion."""
    rows, cols = h.shape
    area = cell * cell
    for it in range(iterations):
        hf = priority_flood(h)
        rec, dist = d8_receivers(hf, cell)
        acc, order = flow_accumulation(hf, rec, area)
        flat = hf.ravel().copy()
        fac = k * dt * acc ** m / dist
        for i in order[::-1]:  # low to high: receivers solved first
            r = rec[i]
            if r != i:
                hi = (flat[i] + fac[i] * flat[r]) / (1.0 + fac[i])
                flat[i] = min(flat[i], max(hi, flat[r]))
        h = flat.reshape(rows, cols)
        h = thermal(h, cell, talus_deg=38, passes=2)
        if (it + 1) % 5 == 0 or it == iterations - 1:
            log(f"  erosion {it + 1}/{iterations}")
    return h


def thermal(h, cell, talus_deg=38, passes=2, rate=0.4):
    talus = math.tan(math.radians(talus_deg)) * cell
    for _ in range(passes):
        delta = np.zeros_like(h)
        pad = np.pad(h, 1, mode="edge")
        rows, cols = h.shape
        for dy, dx in ((0, 1), (1, 0), (1, 1), (1, -1)):
            nb = pad[1 + dy:1 + dy + rows, 1 + dx:1 + dx + cols]
            d = h - nb
            lim = talus * math.hypot(dy, dx)
            move = np.where(np.abs(d) > lim, (np.abs(d) - lim) * np.sign(d) * rate * 0.25, 0)
            delta -= move
            # deposit on neighbour (shift back)
            dep = np.zeros_like(h)
            ys = slice(max(dy, 0), rows + min(dy, 0))
            xs = slice(max(dx, 0), cols + min(dx, 0))
            ys0 = slice(max(-dy, 0), rows + min(-dy, 0))
            xs0 = slice(max(-dx, 0), cols + min(-dx, 0))
            dep[ys, xs] = move[ys0, xs0]
            delta += dep
        h = h + delta
    return h


def trace_main_river(acc, rec, shape, min_area):
    """Follow the largest drainage from its outlet upstream; returns list of (r, c)."""
    rows, cols = shape
    donors_best = np.full(acc.size, -1)
    donors_acc = np.zeros(acc.size)
    idx = np.arange(acc.size)
    nz = rec != idx
    for i in idx[nz]:
        r = rec[i]
        if acc[i] > donors_acc[r]:
            donors_acc[r] = acc[i]
            donors_best[r] = i
    outlet = int(np.argmax(np.where(nz, -1, acc)))  # biggest edge outlet
    path = [outlet]
    cur = outlet
    while donors_best[cur] >= 0 and acc[donors_best[cur]] >= min_area:
        cur = donors_best[cur]
        path.append(cur)
    path.reverse()  # source -> outlet
    return [(p // cols, p % cols) for p in path]


# --------------------------------------------------------------------------- main
def generate(args):
    rng = np.random.default_rng(args.seed)
    size = args.size
    if size not in VALID_SIZES:
        raise SystemExit(f"--size must be one of {sorted(VALID_SIZES)}")
    world_m = (size - 1) * args.meters_per_px
    coarse = args.coarse
    cell_c = world_m / (coarse - 1)
    log(f"Map {world_m:.0f} m wide, {size}px final, {coarse}px erosion grid ({cell_c:.2f} m/cell)")

    # 1. base shape --------------------------------------------------------
    shp = (coarse, coarse)
    yy, xx = np.meshgrid(np.linspace(0, 1, coarse), np.linspace(0, 1, coarse), indexing="ij")
    warp = (fbm(shp, 2, 3, rng) * 0.35, fbm(shp, 2, 3, rng) * 0.35)
    broad = normalize(fbm(shp, 3, 5, rng, gain=0.5))
    ridges = normalize(fbm(shp, 4, 6, rng, gain=0.48, warp=warp, ridged=True))
    # mountains concentrated in one corner, rolling lowland elsewhere
    corner = smoothstep(0.25, 1.1, (1 - yy) * 0.6 + xx * 0.6 + fbm(shp, 2, 2, rng) * 0.25)
    tilt = (1 - yy) * 0.35 + xx * 0.15
    h = 0.45 * broad + 0.55 * ridges * (0.25 + 0.75 * corner) + tilt
    h = normalize(h) * args.relief
    log("Base shape done")

    # 2. erosion -----------------------------------------------------------
    h = stream_power(h, cell_c, args.erosion_iters, k=args.erosion_k, m=0.5, dt=1.0, rng=rng)
    h = ndimage.gaussian_filter(h, 0.6)
    h = (h - h.min())
    h = h / h.max() * args.relief

    # tiny jitter breaks up perfectly flat filled areas, which otherwise give dead-straight D8 channels
    h_j = h + rng.standard_normal(h.shape) * 0.08 + fbm(shp, 24, 2, rng) * 0.6
    hf = priority_flood(h_j)
    rec, dist = d8_receivers(hf, cell_c)
    acc, _ = flow_accumulation(hf, rec, cell_c * cell_c)
    river_min_area = args.river_km2 * 1e6
    path = trace_main_river(acc, rec, shp, river_min_area)
    log(f"Main river: {len(path)} cells (~{len(path) * cell_c / 1000:.1f} km)")
    streams_c = acc.reshape(shp) > args.stream_km2 * 1e6

    # 3. upsample + detail ---------------------------------------------------
    s = (coarse - 1) / (size - 1)
    coords = np.arange(size) * s
    Y, X = np.meshgrid(coords, coords, indexing="ij")
    H = ndimage.map_coordinates(h, [Y, X], order=3, mode="nearest")
    # meander small streams: sample their mask through a low-frequency warp (~3 cells)
    wr = np.random.default_rng(args.seed + 500)
    wy = fbm((coarse, coarse), 10, 3, wr) * 3.0
    wx = fbm((coarse, coarse), 10, 3, wr) * 3.0
    WY = ndimage.map_coordinates(wy, [Y, X], order=1)
    WX = ndimage.map_coordinates(wx, [Y, X], order=1)
    streams_soft = ndimage.gaussian_filter(streams_c.astype(float), 0.8)
    streams = ndimage.map_coordinates(streams_soft, [Y + WY, X + WX], order=1, mode="nearest") > 0.3
    del Y, X, WY, WX
    log("Upsampled")
    detail_rng = np.random.default_rng(args.seed + 1000)
    fine = (size, size)
    detail = fbm(fine, int(world_m / 120), 4, detail_rng, gain=0.5)  # ~120 m features
    micro = fbm(fine, int(world_m / 15), 2, detail_rng, gain=0.5)    # ~15 m bumps
    H += detail * 2.5 + micro * 0.35
    log("Detail added")

    # 4. carve river ---------------------------------------------------------
    river_px = np.array([(r / s, c / s) for r, c in path])
    # densify centreline at ~1 px steps
    seg = np.diff(river_px, axis=0)
    n = np.maximum(1, np.ceil(np.hypot(seg[:, 0], seg[:, 1])).astype(int))
    dense = np.concatenate([river_px[i] + np.outer(np.linspace(0, 1, n[i], endpoint=False), seg[i])
                            for i in range(len(seg))] + [river_px[-1:]])
    dense = ndimage.gaussian_filter1d(dense, 14, axis=0, mode="nearest")
    # gentle meanders perpendicular to flow (amplitude ~12 m, wavelength ~150-300 m)
    tang = np.gradient(dense, axis=0)
    tang /= np.linalg.norm(tang, axis=1, keepdims=True) + 1e-9
    perp = np.stack([-tang[:, 1], tang[:, 0]], axis=1)
    arc = np.arange(len(dense)) * args.meters_per_px
    mr = np.random.default_rng(args.seed + 700)
    ph1, ph2 = mr.uniform(0, 2 * np.pi, 2)
    off = (8 * np.sin(arc / 160 * 2 * np.pi / 2 + ph1) + 5 * np.sin(arc / 90 * 2 * np.pi / 2 + ph2)) / args.meters_per_px
    off[:40] *= np.linspace(0, 1, min(40, len(off)))  # keep the source and outlet in place
    off[-40:] *= np.linspace(1, 0, min(40, len(off)))
    dense = dense + perp * off[:, None]
    dense[:, 0] = np.clip(dense[:, 0], 0, size - 1)
    dense[:, 1] = np.clip(dense[:, 1], 0, size - 1)
    # width grows downstream
    t = np.linspace(0, 1, len(dense))
    width_m = args.river_width_min + (args.river_width_max - args.river_width_min) * t
    centre = np.zeros(fine, bool)
    rr = np.clip(np.round(dense[:, 0]).astype(int), 0, size - 1)
    cc = np.clip(np.round(dense[:, 1]).astype(int), 0, size - 1)
    centre[rr, cc] = True
    dist_px, (iy, ix) = ndimage.distance_transform_edt(~centre, return_indices=True)
    dist_m = dist_px * args.meters_per_px
    # half-width at nearest centreline point
    width_lookup = np.zeros(fine)
    width_lookup[rr, cc] = width_m / 2
    half_w = width_lookup[iy, ix]
    del iy, ix
    # river surface follows a smoothed, monotonic bed profile along the path
    bed = ndimage.map_coordinates(H, [dense[:, 0], dense[:, 1]], order=1)
    bed = np.minimum.accumulate(ndimage.gaussian_filter1d(bed, 25))
    bed_lookup = np.zeros(fine)
    bed_lookup[rr, cc] = bed
    near = dist_m < half_w * 4 + 15
    ny, nx = np.nonzero(near)
    _, (jy, jx) = ndimage.distance_transform_edt(~centre, return_indices=True)
    bed_at = bed_lookup[jy[ny, nx], jx[ny, nx]]
    del jy, jx
    d = dist_m[ny, nx]
    hw = half_w[ny, nx]
    depth = args.river_depth * np.clip(1 - (d / np.maximum(hw, 1)) ** 2, 0, 1)
    channel = bed_at - depth
    bank_blend = smoothstep(hw, hw * 4 + 15, d)  # 0 at water edge, 1 far away
    H[ny, nx] = np.minimum(H[ny, nx], channel * (1 - bank_blend) + H[ny, nx] * bank_blend)
    river_mask = (dist_m < half_w).astype(float)
    log("River carved")

    # small streams: gentle 0.5-1.5 m gullies
    stream_dist = ndimage.distance_transform_edt(~streams) * args.meters_per_px
    H -= 1.2 * np.clip(1 - stream_dist / 6, 0, 1)

    # 5. masks ---------------------------------------------------------------
    gy, gx = np.gradient(H, args.meters_per_px)
    slope_deg = np.degrees(np.arctan(np.hypot(gx, gy)))
    aspect_north = -gy / (np.hypot(gx, gy) + 1e-6)  # +1 north-facing (image up = north)
    alt = normalize(H)
    mrng = np.random.default_rng(args.seed + 2000)
    meadow_n = fbm(fine, int(world_m / 500), 3, mrng)
    meadows = smoothstep(0.42, 0.55, meadow_n) * (1 - smoothstep(10, 20, slope_deg))
    treeline = 1 - smoothstep(0.82, 0.95, alt)
    steep = 1 - smoothstep(32, 45, slope_deg)
    water_gap = smoothstep(0, 8, dist_m - half_w)
    density = treeline * steep * water_gap * (1 - meadows)
    density *= 0.75 + 0.25 * normalize(fbm(fine, int(world_m / 200), 2, mrng))
    density = ndimage.gaussian_filter(density, 2)
    conifer = np.clip(smoothstep(0.3, 0.75, alt) + 0.2 * aspect_north + 0.15 * fbm(fine, 12, 2, mrng), 0, 1)
    rock = smoothstep(35, 48, slope_deg)

    # 6. write ---------------------------------------------------------------
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    relief = float(H.max() - H.min())
    H -= H.min()
    z_scale = math.ceil(relief * 1.02 / 512 * 100 * 100) / 100  # UE Z scale (%)
    full_range_m = 512 * z_scale / 100
    u16 = np.clip(np.round(H / full_range_m * 65535), 0, 65535).astype(np.uint16)
    Image.fromarray(u16).save(out / "Heightmap.png")  # PIL writes I;16 as 16-bit PNG

    def save_mask(name, a):
        Image.fromarray(np.clip(np.round(a * 255), 0, 255).astype(np.uint8)).save(out / f"Mask_{name}.png")

    save_mask("ForestDensity", density)
    save_mask("ConiferRatio", conifer)
    save_mask("Meadow", meadows)
    save_mask("Rock", rock)
    save_mask("River", river_mask)
    save_mask("Slope", np.clip(slope_deg / 90, 0, 1))

    # landscape is centred on its actor; world X/Y origin at map centre
    half = world_m / 2
    z_offset_cm = 256 * z_scale  # actor Z so heightmap value 0 sits at Z = 0
    step = max(1, int(20 / args.meters_per_px))
    with open(out / "RiverSpline.csv", "w") as f:
        f.write("Index,X_cm,Y_cm,Z_cm,Width_cm\n")
        for i in range(0, len(dense), step):
            r, c = dense[i]
            ri, ci = int(round(r)), int(round(c))
            z = float(H[min(ri, size - 1), min(ci, size - 1)]) + args.river_depth * 0.7
            f.write(f"{i // step},{(c * args.meters_per_px - half) * 100:.1f},"
                    f"{(r * args.meters_per_px - half) * 100:.1f},{z * 100:.1f},{width_m[i] * 100:.1f}\n")

    comps, secs = VALID_SIZES[size]
    meta = {
        "seed": args.seed,
        "heightmap": "Heightmap.png",
        "resolution": size,
        "world_size_m": world_m,
        "relief_m": round(relief, 1),
        "landscape_import": {
            "section_size_quads": SECTION_QUADS,
            "sections_per_component": f"{secs}x{secs}",
            "number_of_components": f"{comps}x{comps}",
            "scale_cm": [args.meters_per_px * 100, args.meters_per_px * 100, z_scale],
            "location_cm": [0, 0, round(z_offset_cm, 1)],
        },
        "river": {"length_km": round(len(dense) * args.meters_per_px / 1000, 2),
                  "width_m": [args.river_width_min, args.river_width_max]},
        "forest_cover_pct": round(float((density > 0.3).mean() * 100), 1),
    }
    (out / "terrain.json").write_text(json.dumps(meta, indent=2))

    # preview ------------------------------------------------------------------
    pv = 1024
    zoomf = pv / size
    Hs = ndimage.zoom(H, zoomf, order=1)
    light = np.array([-1, -1, 1.6]); light /= np.linalg.norm(light)
    py, px = np.gradient(Hs, args.meters_per_px / zoomf)
    nrm = np.dstack([-px, -py, np.ones_like(Hs)]); nrm /= np.linalg.norm(nrm, axis=2, keepdims=True)
    shade = np.clip(nrm @ light, 0, 1)[..., None]
    a = normalize(Hs)[..., None]
    low, high = np.array([0.42, 0.50, 0.30]), np.array([0.62, 0.58, 0.52])
    base = low * (1 - a) + high * a
    dens = ndimage.zoom(density, zoomf, order=1)[..., None]
    forest = np.array([0.16, 0.30, 0.15])
    base = base * (1 - 0.75 * dens) + forest * 0.75 * dens
    rk = ndimage.zoom(rock, zoomf, order=1)[..., None]
    base = base * (1 - rk) + np.array([0.55, 0.53, 0.50]) * rk
    rgb = base * (0.35 + 0.85 * shade)
    rv = ndimage.zoom(river_mask, zoomf, order=1) > 0.15
    st = ndimage.zoom(streams.astype(float), zoomf, order=1) > 0.3
    rgb[st] = rgb[st] * 0.5 + np.array([0.25, 0.42, 0.6]) * 0.5
    rgb[rv] = [0.20, 0.38, 0.62]
    Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).save(out / "Preview.png")
    log(f"Done. Relief {relief:.0f} m, Z scale {z_scale}, forest cover {meta['forest_cover_pct']}%")
    return meta


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--seed", type=int, default=7)
    p.add_argument("--size", type=int, default=4033, help="landscape vertices per side")
    p.add_argument("--meters-per-px", type=float, default=1.0)
    p.add_argument("--relief", type=float, default=320.0, help="target height range in metres")
    p.add_argument("--coarse", type=int, default=769, help="erosion grid resolution")
    p.add_argument("--erosion-iters", type=int, default=20)
    p.add_argument("--erosion-k", type=float, default=2.5e-4)
    p.add_argument("--river-km2", type=float, default=1.2, help="drainage area where the main river starts")
    p.add_argument("--stream-km2", type=float, default=0.25, help="drainage area for small streams")
    p.add_argument("--river-width-min", type=float, default=4.0)
    p.add_argument("--river-width-max", type=float, default=14.0)
    p.add_argument("--river-depth", type=float, default=2.0)
    p.add_argument("--out", default=str(Path(__file__).resolve().parents[2] / "Terrain"))
    p.add_argument("--quick", action="store_true", help="fast preview: coarse 385, 8 erosion passes")
    args = p.parse_args()
    if args.quick:
        args.coarse, args.erosion_iters = 385, 8
    generate(args)


if __name__ == "__main__":
    main()
