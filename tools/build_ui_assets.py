#!/usr/bin/env python3
"""
Procedural vector/SDF UI asset generator for AssaultCube Modern Tactical.

Generates:
  - packages/misc/modern_emblem.png   (512x512 RGBA, true alpha=0 exterior)
  - packages/misc/modern_menu_bg.png  (1920x1080 RGB, dark tactical backdrop + left scrim)
  - packages/misc/scope.png           (1024x1024 RGBA, centered tactical mil-dot scope)

Zero external dependencies: pure Python 3 standard library (math, struct, zlib).
"""

from __future__ import annotations

import argparse
import math
import os
import struct
import time
import zlib
from typing import Iterable, List, Sequence, Tuple


# ---------------------------------------------------------------------------
# Shared AssaultCube Modern Tactical Palette
# ---------------------------------------------------------------------------
PAL_BG_DARK = (10, 13, 12)         # #0A0D0C
PAL_BG_MID = (18, 22, 20)          # #121614
PAL_BG_ACCENT = (20, 26, 23)       # #141A17
PAL_SURFACE = (16, 21, 19)         # #101513
PAL_SURFACE_ALT = (23, 30, 27)     # #171E1B
PAL_HAIRLINE = (44, 53, 48)        # #2C3530
PAL_HAIRLINE_HI = (56, 68, 62)     # #38443E
PAL_OFFWHITE = (236, 239, 233)     # #ECEFE9
PAL_SAGE_GREY = (139, 152, 144)    # #8B9890
PAL_SAGE_ACCENT = (110, 148, 122)  # #6E947A
PAL_BRASS = (216, 162, 58)         # #D8A23A
PAL_BRASS_DIM = (158, 120, 48)     # #9E7830
PAL_SCOPE_HOUSING = (3, 4, 5)      # #030405
PAL_RETICLE_DARK = (7, 9, 9)       # #070909


# ---------------------------------------------------------------------------
# Minimal Pure-Python PNG Encoder & Validator
# ---------------------------------------------------------------------------
def _png_chunk(tag: bytes, payload: bytes) -> bytes:
    header = tag + payload
    return struct.pack(">I", len(payload)) + header + struct.pack(">I", zlib.crc32(header) & 0xFFFFFFFF)


def write_png(path: str, width: int, height: int, raw_pixels: bytearray, has_alpha: bool) -> None:
    """Write an 8-bit RGB (colortype=2) or RGBA (colortype=6) PNG using Sub filtering."""
    bpp = 4 if has_alpha else 3
    color_type = 6 if has_alpha else 2
    stride = width * bpp

    # Apply PNG Sub filter (type 1) per scanline for compact compression
    filtered = bytearray((stride + 1) * height)
    for y in range(height):
        src_off = y * stride
        dst_off = y * (stride + 1)
        filtered[dst_off] = 1  # Sub filter
        row_src = raw_pixels[src_off : src_off + stride]
        filtered[dst_off + 1 : dst_off + 1 + bpp] = row_src[:bpp]
        for i in range(bpp, stride):
            filtered[dst_off + 1 + i] = (row_src[i] - row_src[i - bpp]) & 0xFF

    compressed = zlib.compress(bytes(filtered), level=6)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0)

    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(_png_chunk(b"IHDR", ihdr))
        f.write(_png_chunk(b"IDAT", compressed))
        f.write(_png_chunk(b"IEND", b""))


def read_png_info(path: str) -> Tuple[int, int, int, int, bytearray]:
    """Read and unfilter PNG to validate structure and inspect pixel/alpha values."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: invalid PNG signature")

    pos = 8
    w = h = bd = ct = 0
    idat = bytearray()
    saw_iend = False
    while pos < len(data):
        ln, ctype = struct.unpack(">I4s", data[pos : pos + 8])
        chunk = data[pos + 8 : pos + 8 + ln]
        crc_expected = struct.unpack(">I", data[pos + 8 + ln : pos + 12 + ln])[0]
        if (zlib.crc32(ctype + chunk) & 0xFFFFFFFF) != crc_expected:
            raise ValueError(f"{path}: CRC mismatch in {ctype!r}")
        pos += 12 + ln
        if ctype == b"IHDR":
            w, h, bd, ct = struct.unpack(">IIBB", chunk[:10])
        elif ctype == b"IDAT":
            idat.extend(chunk)
        elif ctype == b"IEND":
            saw_iend = True
            break

    if not saw_iend or w <= 0 or h <= 0 or bd != 8 or ct not in (2, 6):
        raise ValueError(f"{path}: unsupported or incomplete PNG ({w}x{h} bd={bd} ct={ct})")

    bpp = 4 if ct == 6 else 3
    raw = zlib.decompress(bytes(idat))
    expected_len = (1 + w * bpp) * h
    if len(raw) != expected_len:
        raise ValueError(f"{path}: decompressed length {len(raw)} != {expected_len}")

    out = bytearray(w * h * bpp)
    stride = 1 + w * bpp
    prev = bytearray(w * bpp)
    for y in range(h):
        ftype = raw[y * stride]
        row = bytearray(raw[y * stride + 1 : (y + 1) * stride])
        for i in range(len(row)):
            a = row[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if ftype == 1:
                row[i] = (row[i] + a) & 0xFF
            elif ftype == 2:
                row[i] = (row[i] + b) & 0xFF
            elif ftype == 3:
                row[i] = (row[i] + ((a + b) >> 1)) & 0xFF
            elif ftype == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                row[i] = (row[i] + pr) & 0xFF
        out[y * w * bpp : (y + 1) * w * bpp] = row
        prev = row
    return w, h, bd, ct, out


# ---------------------------------------------------------------------------
# Math / SDF Helpers
# ---------------------------------------------------------------------------
def clamp(x: float, lo: float = 0.0, hi: float = 1.0) -> float:
    return lo if x < lo else (hi if x > hi else x)


def smoothstep(edge0: float, edge1: float, x: float) -> float:
    t = clamp((x - edge0) / (edge1 - edge0))
    return t * t * (3.0 - 2.0 * t)


def lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def sd_circle(px: float, py: float, cx: float, cy: float, r: float) -> float:
    return math.hypot(px - cx, py - cy) - r


def sd_segment(px: float, py: float, ax: float, ay: float, bx: float, by: float) -> float:
    pax, pay = px - ax, py - ay
    bax, bay = bx - ax, by - ay
    denom = bax * bax + bay * bay
    if denom <= 1e-12:
        return math.hypot(pax, pay)
    h = clamp((pax * bax + pay * bay) / denom)
    return math.hypot(pax - bax * h, pay - bay * h)


def sd_polygon(px: float, py: float, pts: Sequence[Tuple[float, float]]) -> float:
    """Exact signed distance to a simple closed polygon (negative inside)."""
    n = len(pts)
    d2 = (px - pts[0][0]) ** 2 + (py - pts[0][1]) ** 2
    s = 1.0
    j = n - 1
    for i in range(n):
        xi, yi = pts[i]
        xj, yj = pts[j]
        ex, ey = xj - xi, yj - yi
        wx, wy = px - xi, py - yi
        denom = ex * ex + ey * ey
        proj = clamp((wx * ex + wy * ey) / denom) if denom > 1e-12 else 0.0
        bx, by = wx - ex * proj, wy - ey * proj
        cand = bx * bx + by * by
        if cand < d2:
            d2 = cand

        c0 = py >= yi
        c1 = py < yj
        c2 = ex * wy > ey * wx
        if (c0 and c1 and c2) or ((not c0) and (not c1) and (not c2)):
            s = -s
        j = i
    return s * math.sqrt(d2)


def cov_from_sd(sd: float, aa: float = 0.75) -> float:
    return clamp(0.5 - sd / (2.0 * aa))


def over_rgba(
    dst_r: float, dst_g: float, dst_b: float, dst_a: float,
    src_r: float, src_g: float, src_b: float, src_a: float,
) -> Tuple[float, float, float, float]:
    """Porter-Duff Source-Over in premultiplied working space, returning premul + alpha."""
    inv = 1.0 - src_a
    return (
        src_r * src_a + dst_r * inv,
        src_g * src_a + dst_g * inv,
        src_b * src_a + dst_b * inv,
        src_a + dst_a * inv,
    )


# ---------------------------------------------------------------------------
# 1. modern_emblem.png (512x512 RGBA, true transparent exterior)
# ---------------------------------------------------------------------------
def build_modern_emblem(out_path: str, size: int = 512) -> None:
    """
    Minimalist geometric tactical crest for AssaultCube:
      - True transparent background (alpha = 0 outside shield silhouette).
      - Chamfered octagonal/hex shield in dark slate (#101513) with crisp
        off-white (#ECEFE9) outer perimeter frame and subtle inner hairline (#38443E).
      - Precision upward brass (#D8A23A) primary chevron + off-white secondary chevron.
      - Top optical aperture arc with cardinal ticks + bottom geometric diamond keystone.
      - Zero fake bevels, zero neon glow, flat razor-sharp anti-aliased vector art.
    """
    cx = cy = size * 0.5
    sc = size / 512.0

    # Outer shield silhouette (symmetrical around cx, normalized around 512x512)
    outer_shield = [
        (256.0 * sc, 54.0 * sc),
        (406.0 * sc, 114.0 * sc),
        (406.0 * sc, 286.0 * sc),
        (366.0 * sc, 366.0 * sc),
        (256.0 * sc, 458.0 * sc),
        (146.0 * sc, 366.0 * sc),
        (106.0 * sc, 286.0 * sc),
        (106.0 * sc, 114.0 * sc),
    ]
    inner_shield = [
        (256.0 * sc, 69.0 * sc),
        (392.0 * sc, 123.0 * sc),
        (392.0 * sc, 282.0 * sc),
        (355.0 * sc, 356.0 * sc),
        (256.0 * sc, 440.0 * sc),
        (157.0 * sc, 356.0 * sc),
        (120.0 * sc, 282.0 * sc),
        (120.0 * sc, 123.0 * sc),
    ]
    hairline_shield = [
        (256.0 * sc, 80.0 * sc),
        (382.0 * sc, 130.0 * sc),
        (382.0 * sc, 277.0 * sc),
        (347.0 * sc, 347.0 * sc),
        (256.0 * sc, 426.0 * sc),
        (165.0 * sc, 347.0 * sc),
        (130.0 * sc, 277.0 * sc),
        (130.0 * sc, 130.0 * sc),
    ]

    # Upper primary chevron (muted brass #D8A23A)
    chev_top = [
        (256.0 * sc, 174.0 * sc),
        (344.0 * sc, 240.0 * sc),
        (344.0 * sc, 276.0 * sc),
        (256.0 * sc, 210.0 * sc),
        (168.0 * sc, 276.0 * sc),
        (168.0 * sc, 240.0 * sc),
    ]
    # Lower structural chevron (crisp off-white #ECEFE9)
    chev_bot = [
        (256.0 * sc, 232.0 * sc),
        (344.0 * sc, 298.0 * sc),
        (344.0 * sc, 330.0 * sc),
        (256.0 * sc, 264.0 * sc),
        (168.0 * sc, 330.0 * sc),
        (168.0 * sc, 298.0 * sc),
    ]
    # Lower geometric cube/diamond keystone (sage accent #6E947A + off-white core)
    diamond_outer = [
        (256.0 * sc, 314.0 * sc),
        (274.0 * sc, 332.0 * sc),
        (256.0 * sc, 350.0 * sc),
        (238.0 * sc, 332.0 * sc),
    ]
    diamond_core = [
        (256.0 * sc, 324.0 * sc),
        (264.0 * sc, 332.0 * sc),
        (256.0 * sc, 340.0 * sc),
        (248.0 * sc, 332.0 * sc),
    ]

    # Side flank notch cutouts (carves a clean tactical waist notch into the outer frame)
    notch_l = [
        (100.0 * sc, 232.0 * sc),
        (120.0 * sc, 244.0 * sc),
        (120.0 * sc, 266.0 * sc),
        (100.0 * sc, 276.0 * sc),
    ]
    notch_r = [
        (412.0 * sc, 232.0 * sc),
        (392.0 * sc, 244.0 * sc),
        (392.0 * sc, 266.0 * sc),
        (412.0 * sc, 276.0 * sc),
    ]

    # Top reticle arc center & radius
    arc_cx, arc_cy, arc_r = 256.0 * sc, 186.0 * sc, 64.0 * sc

    pixels = bytearray(size * size * 4)
    aa = 0.72 * sc

    # Bounding box for fast alpha=0 outside
    min_x = int(96 * sc)
    max_x = int(416 * sc)
    min_y = int(48 * sc)
    max_y = int(464 * sc)

    for y in range(min_y, max_y + 1):
        py = y + 0.5
        row_off = y * size * 4
        for x in range(min_x, max_x + 1):
            px = x + 0.5

            # Shield silhouette with subtle side notches
            d_outer = sd_polygon(px, py, outer_shield)
            if d_outer > 2.5 * sc:
                continue

            d_notch = min(sd_polygon(px, py, notch_l), sd_polygon(px, py, notch_r))
            d_sil = max(d_outer, -d_notch)
            sil_cov = cov_from_sd(d_sil, aa)
            if sil_cov <= 0.0:
                continue

            d_inner = sd_polygon(px, py, inner_shield)
            inner_cov = cov_from_sd(d_inner, aa)

            # Frame ring (outer_shield minus inner_shield) in crisp muted off-white
            frame_cov = clamp(sil_cov - inner_cov)
            # Subtle dark-slate base inside shield (#101513, alpha=0.96 inside)
            pr, pg, pb, pa = 0.0, 0.0, 0.0, 0.0
            if inner_cov > 0.0:
                pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, 16.0, 21.0, 19.0, inner_cov * 0.96)
            if frame_cov > 0.0:
                # Crisp cool off-white perimeter (#DDE3DC)
                pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, 221.0, 227.0, 220.0, frame_cov)

            # Inner hairline border (#38443E)
            d_hair = abs(sd_polygon(px, py, hairline_shield)) - 1.15 * sc
            hair_cov = cov_from_sd(d_hair, aa) * inner_cov
            if hair_cov > 0.0:
                pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, 56.0, 68.0, 62.0, hair_cov * 0.90)

            # Top tactical reticle arc (upper 130 deg sweep, broken at top cardinal tick)
            dx, dy = px - arc_cx, py - arc_cy
            ang = math.degrees(math.atan2(dy, dx))  # -90 is straight up
            d_arc_rad = abs(math.hypot(dx, dy) - arc_r) - 1.65 * sc
            in_arc_sweep = (-150.0 <= ang <= -98.0) or (-82.0 <= ang <= -30.0)
            if in_arc_sweep:
                arc_cov = cov_from_sd(d_arc_rad, aa) * inner_cov
                if arc_cov > 0.0:
                    pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, 139.0, 152.0, 144.0, arc_cov * 0.92)

            # Top cardinal tick + flanking brass pip
            d_tick = sd_segment(px, py, 256.0 * sc, 108.0 * sc, 256.0 * sc, 134.0 * sc) - 1.75 * sc
            tick_cov = cov_from_sd(d_tick, aa) * inner_cov
            if tick_cov > 0.0:
                pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, 236.0, 239.0, 233.0, tick_cov * 0.95)

            d_pip = sd_circle(px, py, 256.0 * sc, 150.0 * sc, 4.2 * sc)
            pip_cov = cov_from_sd(d_pip, aa) * inner_cov
            if pip_cov > 0.0:
                pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, 216.0, 162.0, 58.0, pip_cov)

            # Horizontal micro-crosshair wings on upper reticle
            d_wing = min(
                sd_segment(px, py, 166.0 * sc, 186.0 * sc, 182.0 * sc, 186.0 * sc) - 1.3 * sc,
                sd_segment(px, py, 330.0 * sc, 186.0 * sc, 346.0 * sc, 186.0 * sc) - 1.3 * sc,
            )
            wing_cov = cov_from_sd(d_wing, aa) * inner_cov
            if wing_cov > 0.0:
                pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, 110.0, 148.0, 122.0, wing_cov * 0.85)

            # Upper Chevron (Muted Brass #D8A23A, subtle geometric split shading right half slightly deeper)
            d_ct = sd_polygon(px, py, chev_top)
            ct_cov = cov_from_sd(d_ct, aa) * inner_cov
            if ct_cov > 0.0:
                if px >= cx:
                    # Subtle flat architectural facet contrast (5% darker right wing, zero fake glow)
                    cr, cg, cb = 196.0, 146.0, 50.0
                else:
                    cr, cg, cb = 222.0, 168.0, 62.0
                pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, cr, cg, cb, ct_cov)

            # Lower Chevron (Crisp Off-White #ECEFE9, subtle flat facet split)
            d_cb = sd_polygon(px, py, chev_bot)
            cb_cov = cov_from_sd(d_cb, aa) * inner_cov
            if cb_cov > 0.0:
                if px >= cx:
                    cr, cg, cb = 204.0, 210.0, 204.0
                else:
                    cr, cg, cb = 236.0, 239.0, 233.0
                pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, cr, cg, cb, cb_cov)

            # Lower Keystone Diamond + Crosshair Ticks
            d_do = sd_polygon(px, py, diamond_outer)
            d_dc = sd_polygon(px, py, diamond_core)
            do_cov = clamp(cov_from_sd(d_do, aa) - cov_from_sd(d_dc, aa)) * inner_cov
            if do_cov > 0.0:
                pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, 110.0, 148.0, 122.0, do_cov * 0.95)
            dc_cov = cov_from_sd(d_dc, aa) * inner_cov
            if dc_cov > 0.0:
                pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, 216.0, 162.0, 58.0, dc_cov)

            d_bot_ticks = min(
                sd_segment(px, py, 216.0 * sc, 332.0 * sc, 230.0 * sc, 332.0 * sc) - 1.35 * sc,
                sd_segment(px, py, 282.0 * sc, 332.0 * sc, 296.0 * sc, 332.0 * sc) - 1.35 * sc,
                sd_segment(px, py, 256.0 * sc, 358.0 * sc, 256.0 * sc, 382.0 * sc) - 1.35 * sc,
            )
            bt_cov = cov_from_sd(d_bot_ticks, aa) * inner_cov
            if bt_cov > 0.0:
                pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, 139.0, 152.0, 144.0, bt_cov * 0.85)

            # Unpremultiply cleanly for straight-alpha PNG
            if pa > 1e-6:
                r = int(clamp(round(pr / pa), 0, 255))
                g = int(clamp(round(pg / pa), 0, 255))
                b = int(clamp(round(pb / pa), 0, 255))
                a = int(clamp(round(pa * 255.0), 0, 255))
                off = row_off + x * 4
                pixels[off] = r
                pixels[off + 1] = g
                pixels[off + 2] = b
                pixels[off + 3] = a

    write_png(out_path, size, size, pixels, has_alpha=True)


# ---------------------------------------------------------------------------
# 2. modern_menu_bg.png (1920x1080 RGB, dark tactical topo + architectural scrim)
# ---------------------------------------------------------------------------
def _elev_field(nx: float, ny: float) -> float:
    """Smooth multi-frequency analytical terrain/topo elevation field in [~ -1, +1]."""
    return (
        0.52 * math.sin(nx * 4.3 + ny * 2.1 + 0.4)
        + 0.34 * math.cos(nx * 7.6 - ny * 4.8 + 1.1)
        + 0.22 * math.sin(nx * 13.4 + ny * 9.7 - 0.7)
        + 0.13 * math.cos(nx * 21.0 - ny * 16.5 + 2.3)
        + 0.08 * math.sin(nx * 31.0 + ny * 26.0)
    )


def build_modern_menu_bg(out_path: str, width: int = 1920, height: int = 1080) -> None:
    """
    Atmospheric dark tactical backdrop (#0A0D0C -> #141A17):
      - Smooth left-side dark scrim (x = 0..42%) so left-rail typography pops cleanly.
      - Subtle architectural elevation planes & hairline tactical grid on right half.
      - Crisp anti-aliased topographic iso-contours with faint index lines & sage/brass accents.
      - Subtle radial tactical range-ring geometry off-right (center ~ (0.71, 0.49)).
      - Fine deterministic film grain (±1.5 LSB) to prevent dark gradient banding.
    """
    # Precompute coarse grid for smooth analytical field + central-difference gradient
    # Evaluate directly on a 480x270 grid (exact 4x4 block) and bilinearly interpolate at 1920x1080
    gw, gh = width // 4, height // 4
    grid_e = [[0.0] * (gw + 2) for _ in range(gh + 2)]
    inv_gw = 1.0 / gw
    inv_gh = 1.0 / gh
    aspect = width / float(height)
    for gy in range(gh + 2):
        ny = gy * inv_gh
        for gx in range(gw + 2):
            nx = gx * inv_gw * aspect
            grid_e[gy][gx] = _elev_field(nx, ny)

    # Precompute per-column scrim & horizontal base tone
    scrim_x = [0.0] * width
    col_t = [0.0] * width
    for x in range(width):
        u = x / float(width)
        # Left rail (u <= 0.22) is ~98% dark scrim; fades smoothly to 0 by u = 0.56
        s = 1.0 - smoothstep(0.14, 0.56, u)
        scrim_x[x] = s
        # Right-side atmospheric shift peaking smoothly around u = 0.72
        col_t[x] = smoothstep(0.10, 0.78, u) * (1.0 - 0.35 * smoothstep(0.78, 1.05, u))

    row_v = [0.0] * height
    for y in range(height):
        v = y / float(height)
        # Slight vertical atmospheric darkening top/bottom
        row_v[y] = 1.0 - 0.28 * ((v - 0.46) * 2.0) ** 2

    # Subtle tactical azimuth focal center (right side of composition)
    arc_cx = width * 0.715
    arc_cy = height * 0.485
    r_inner = height * 0.255
    r_mid = height * 0.425
    r_outer = height * 0.615

    # Precompute architectural grid lines (160px spacing)
    grid_step = 160
    grid_mask_x = [0.0] * width
    for x in range(width):
        d = abs((x % grid_step) - 0)
        d = min(d, grid_step - d)
        if d <= 1:
            grid_mask_x[x] = 1.0 if d == 0 else 0.35

    pixels = bytearray(width * height * 3)
    contour_freq = 7.5
    inv_4 = 0.25

    for y in range(height):
        gy_f = y * inv_4
        gy0 = int(gy_f)
        fy = gy_f - gy0
        row0 = grid_e[gy0]
        row1 = grid_e[gy0 + 1]
        row2 = grid_e[min(gh + 1, gy0 + 2)]
        rv = row_v[y]

        dy_arc = (y + 0.5) - arc_cy
        dy_arc2 = dy_arc * dy_arc
        ymod = y % grid_step
        dy_grid = min(ymod, grid_step - ymod)
        is_grid_y = dy_grid <= 1
        y_grid_w = 1.0 if dy_grid == 0 else (0.35 if dy_grid == 1 else 0.0)

        # Subtle architectural horizontal shear planes
        diag_band1 = 1.0 - smoothstep(0.0, 90.0, abs((y - 0.64 * height) + 0.14 * width))
        row_off = y * width * 3

        for x in range(width):
            gx_f = x * inv_4
            gx0 = int(gx_f)
            fx = gx_f - gx0

            # Bilinear elevation + smooth gradient magnitude
            e00 = row0[gx0]
            e10 = row0[gx0 + 1]
            e01 = row1[gx0]
            e11 = row1[gx0 + 1]
            ex0 = e00 + (e10 - e00) * fx
            ex1 = e01 + (e11 - e01) * fx
            elev = ex0 + (ex1 - ex0) * fy

            # Central difference in coarse space -> pixel space gradient
            dedx = ((e10 - e00) * (1.0 - fy) + (e11 - e01) * fy) * inv_4
            dedy = ((e01 - e00) * (1.0 - fx) + (e11 - e10) * fx) * inv_4
            grad = math.hypot(dedx, dedy) + 1e-5

            # Base tactical slate gradient (#0A0D0C -> #141A17 / #161E1A)
            tone = col_t[x] * rv
            # Smooth architectural diagonal planes on right half (zero hard X cutoff)
            u = x / float(width)
            plane_mask = smoothstep(0.28, 0.56, u)
            plane = 0.0
            if plane_mask > 0.001:
                d_diag = (x - width * 0.62) * 0.42 + (y - height * 0.55)
                plane = 0.55 * (1.0 - smoothstep(-140.0, 140.0, d_diag))
                d_diag2 = (x - width * 0.78) * -0.58 + (y - height * 0.34)
                plane += 0.45 * smoothstep(-80.0, 160.0, d_diag2)
                plane *= plane_mask

            r = 10.0 + 9.5 * tone + 2.8 * plane
            g = 13.0 + 13.0 * tone + 3.6 * plane
            b = 12.0 + 10.5 * tone + 3.0 * plane

            # Left scrim damping for all detail layers
            detail_vis = 1.0 - 0.92 * scrim_x[x]

            if detail_vis > 0.02:
                # Topographic iso-contour lines
                scaled = elev * contour_freq
                frac = scaled - math.floor(scaled)
                dist_px = min(frac, 1.0 - frac) / (grad * contour_freq)
                if dist_px < 1.35:
                    line_a = (1.0 - smoothstep(0.15, 1.25, dist_px)) * detail_vis
                    idx_line = (int(math.floor(scaled + 0.5)) % 4) == 0
                    if idx_line:
                        # Subtle sage-slate index contour (#2B3731)
                        w = line_a * 0.58
                        r += (44.0 - r) * w
                        g += (58.0 - g) * w
                        b += (50.0 - b) * w
                    else:
                        # Whisper-thin minor contour (#1E2723)
                        w = line_a * 0.34
                        r += (31.0 - r) * w
                        g += (40.0 - g) * w
                        b += (35.0 - b) * w

                # Subtle tactical range rings + crosshair axes centered on right composition
                dx_arc = (x + 0.5) - arc_cx
                rad = math.hypot(dx_arc, dy_arc)
                d_ring = min(abs(rad - r_inner), abs(rad - r_mid), abs(rad - r_outer))
                if d_ring < 1.25:
                    ring_a = (1.0 - smoothstep(0.0, 1.2, d_ring)) * detail_vis
                    if abs(rad - r_mid) < 1.25:
                        # Subtle muted brass hairline accent on primary range ring
                        w = ring_a * 0.22
                        r += (216.0 - r) * w
                        g += (162.0 - g) * w
                        b += (58.0 - b) * w
                    else:
                        w = ring_a * 0.28
                        r += (56.0 - r) * w
                        g += (68.0 - g) * w
                        b += (62.0 - b) * w

                # Delicate axial crosshair lines & tick crosses through (arc_cx, arc_cy)
                if abs(dx_arc) < 1.0 or abs(dy_arc) < 1.0:
                    if abs(rad - r_mid) < 140.0 and rad > r_inner * 0.45:
                        ax_w = 0.18 * detail_vis * (1.0 - smoothstep(0.0, 1.0, min(abs(dx_arc), abs(dy_arc))))
                        r += (64.0 - r) * ax_w
                        g += (78.0 - g) * ax_w
                        b += (70.0 - b) * ax_w

                # Subtle architectural grid hairlines & intersection `+` ticks
                gx_w = grid_mask_x[x]
                if gx_w > 0.0 and is_grid_y:
                    # Intersection micro-crosshair
                    tw = max(gx_w, y_grid_w) * 0.24 * detail_vis
                    r += (68.0 - r) * tw
                    g += (82.0 - g) * tw
                    b += (74.0 - b) * tw
                elif (gx_w > 0.0 and dy_grid <= 8) or (y_grid_w > 0.0 and (x % grid_step <= 8 or grid_step - (x % grid_step) <= 8)):
                    tw = 0.28 * detail_vis
                    r += (58.0 - r) * tw
                    g += (72.0 - g) * tw
                    b += (64.0 - b) * tw

                # Tiny minimalist `+` focal reticle with muted brass center pip at (arc_cx, arc_cy)
                if rad < 11.0:
                    if rad < 1.8:
                        pw = 0.42 * detail_vis * (1.0 - smoothstep(1.0, 1.8, rad))
                        r += (216.0 - r) * pw
                        g += (162.0 - g) * pw
                        b += (58.0 - b) * pw
                    elif (abs(dx_arc) < 0.8 and 4.0 <= abs(dy_arc) <= 10.0) or (abs(dy_arc) < 0.8 and 4.0 <= abs(dx_arc) <= 10.0):
                        pw = 0.32 * detail_vis
                        r += (139.0 - r) * pw
                        g += (152.0 - g) * pw
                        b += (144.0 - b) * pw

            # Enforce left-side dark scrim so left-rail menu typography pops cleanly
            sc = scrim_x[x]
            if sc > 0.0:
                sc_pow = sc * sc
                r = r * (1.0 - 0.78 * sc_pow) + 10.0 * (0.78 * sc_pow)
                g = g * (1.0 - 0.78 * sc_pow) + 13.0 * (0.78 * sc_pow)
                b = b * (1.0 - 0.78 * sc_pow) + 12.0 * (0.78 * sc_pow)

            # Fine deterministic monochrome film grain (eliminates 8-bit dark banding)
            h = ((x * 374761393) ^ (y * 668265263)) & 0xFFFFFFFF
            h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
            grain = (((h >> 24) & 0xFF) / 255.0 - 0.5) * 2.6

            off = row_off + x * 3
            pixels[off] = int(clamp(r + grain, 0.0, 255.0))
            pixels[off + 1] = int(clamp(g + grain, 0.0, 255.0))
            pixels[off + 2] = int(clamp(b + grain, 0.0, 255.0))

    write_png(out_path, width, height, pixels, has_alpha=False)


# ---------------------------------------------------------------------------
# 3. scope.png (1024x1024 RGBA, centered at (0.5, 0.5), aperture R = 0.375)
# ---------------------------------------------------------------------------
def build_scope(out_path: str, size: int = 1024) -> None:
    """
    Minimalist high-resolution tactical sniper reticle:
      - Mathematically centered at (0.5, 0.5) (zero offset!).
      - Preserves renderhud.cpp `border = 0.75` contract (aperture radius R = 0.375 * size = 384px).
      - Outside r >= R: solid #030405 (alpha=255) for seamless widescreen border stretch.
      - Smooth circular optical aperture vignette (r = 0.315*size .. R) with machined lip.
      - Inside aperture: clear glass (alpha=0) with razor-sharp etched reticle (#070909):
        * Thin 1.3px central crosshairs with subtle center gap around pinpoint aim dot.
        * Crisp graduated mil-dot ticks + micro dots along all 4 semi-axes + BDC sub-hashes.
        * Slim chamfered outer stadia posts on left, right, and bottom.
        * Crisp pinpoint center dot (muted brass/amber #D8A23A core inside #070909 rim).
    """
    cx = cy = size * 0.5
    R = size * 0.375          # 384.0 px at 1024x1024 (matches border = 0.75)
    R_vig = size * 0.300      # Smooth optical vignette start (r = 0.30..0.375)
    sc = size / 1024.0

    # Reticle metrics (at 1024x1024)
    hair_half_w = 0.70 * sc   # ~1.4px crisp hairline
    center_gap = 6.5 * sc     # tiny clean breathing room around center dot
    stadia_start = R * 0.48   # 184.3 px from center
    stadia_half_w = 2.6 * sc  # slim 5.2px post (modern minimalist, not clunky)
    stadia_tip_len = 8.0 * sc # 45-deg chamfered taper into hairline

    mil_step = R * 0.115      # 44.16 px per mil division (~4 divisions before stadia)
    mil_ticks = [mil_step * k for k in (1, 2, 3, 4)]
    half_mil_ticks = [mil_step * (k + 0.5) for k in range(4)]

    pixels = bytearray(size * size * 4)
    aa = 0.65 * sc
    hr, hg, hb = PAL_SCOPE_HOUSING
    rr, rg, rb = PAL_RETICLE_DARK

    for y in range(size):
        py = y + 0.5
        dy = py - cy
        ady = abs(dy)
        row_off = y * size * 4

        for x in range(size):
            px = x + 0.5
            dx = px - cx
            adx = abs(dx)
            rad = math.hypot(dx, dy)

            # Outside aperture: solid opaque housing #030405
            if rad >= R + 1.5 * sc:
                off = row_off + x * 4
                pixels[off] = hr
                pixels[off + 1] = hg
                pixels[off + 2] = hb
                pixels[off + 3] = 255
                continue

            # Base optical vignette alpha (0 in clear center, smooth ramp near tube rim)
            pr, pg, pb, pa = 0.0, 0.0, 0.0, 0.0
            if rad >= R_vig:
                t = clamp((rad - R_vig) / (R - R_vig))
                # Smooth optical falloff (r=0.30..0.375) + crisp machined rim step at R - 2px
                vig_a = 0.65 * (t ** 2.6)
                rim_cov = clamp((rad - (R - 2.2 * sc)) / (2.2 * sc))
                outer_a = clamp(vig_a + (1.0 - vig_a) * smoothstep(0.0, 1.0, rim_cov))
                pr, pg, pb, pa = hr * outer_a, hg * outer_a, hb * outer_a, outer_a

            # Reticle features inside aperture (only evaluate near axes/center for speed + clarity)
            ret_cov = 0.0

            # 1. Central hairlines (with tiny open gap around pinpoint center dot)
            if ady < 3.0 * sc and adx >= center_gap - 1.5 * sc:
                d_seg = max(ady - hair_half_w, (center_gap - adx))
                ret_cov = max(ret_cov, cov_from_sd(d_seg, aa))
            if adx < 3.0 * sc and ady >= center_gap - 1.5 * sc:
                d_seg = max(adx - hair_half_w, (center_gap - ady))
                ret_cov = max(ret_cov, cov_from_sd(d_seg, aa))

            # 2. Outer slim chamfered stadia posts (left, right, bottom)
            if ady <= stadia_half_w + 2.0 * sc and adx >= stadia_start - stadia_tip_len - 2.0 * sc:
                # Taper width smoothly from hair_half_w to stadia_half_w across stadia_tip_len
                taper = clamp((adx - (stadia_start - stadia_tip_len)) / stadia_tip_len)
                half_w = lerp(hair_half_w, stadia_half_w, taper)
                ret_cov = max(ret_cov, cov_from_sd(ady - half_w, aa))

            if dy >= stadia_start - stadia_tip_len - 2.0 * sc and adx <= stadia_half_w + 2.0 * sc:
                taper = clamp((dy - (stadia_start - stadia_tip_len)) / stadia_tip_len)
                half_w = lerp(hair_half_w, stadia_half_w, taper)
                ret_cov = max(ret_cov, cov_from_sd(adx - half_w, aa))

            # 3. Graduated mil-dot hashes + micro mil-dots (horizontal + vertical)
            if ady < 14.0 * sc and center_gap < adx < stadia_start:
                for idx, pos in enumerate(mil_ticks):
                    dist_m = abs(adx - pos)
                    if dist_m < 8.0 * sc:
                        # Crisp vertical tick + small mil-dot
                        tick_h = (6.5 if idx == 1 else 4.5) * sc
                        d_t = max(dist_m - 0.60 * sc, ady - tick_h)
                        ret_cov = max(ret_cov, cov_from_sd(d_t, aa) * 0.90)
                        d_dot = math.hypot(dist_m, ady) - 1.65 * sc
                        ret_cov = max(ret_cov, cov_from_sd(d_dot, aa) * 0.95)
                for pos in half_mil_ticks:
                    dist_m = abs(adx - pos)
                    if dist_m < 4.0 * sc:
                        d_t = max(dist_m - 0.50 * sc, ady - 2.6 * sc)
                        ret_cov = max(ret_cov, cov_from_sd(d_t, aa) * 0.72)

            if adx < 14.0 * sc and center_gap < ady < stadia_start:
                for idx, pos in enumerate(mil_ticks):
                    dist_m = abs(ady - pos)
                    if dist_m < 8.0 * sc:
                        tick_w = (7.5 if (dy > 0 and idx == 1) else 4.5) * sc
                        d_t = max(dist_m - 0.60 * sc, adx - tick_w)
                        ret_cov = max(ret_cov, cov_from_sd(d_t, aa) * 0.90)
                        d_dot = math.hypot(adx, dist_m) - 1.65 * sc
                        ret_cov = max(ret_cov, cov_from_sd(d_dot, aa) * 0.95)
                for pos in half_mil_ticks:
                    dist_m = abs(ady - pos)
                    if dist_m < 4.0 * sc:
                        d_t = max(dist_m - 0.50 * sc, adx - 2.6 * sc)
                        ret_cov = max(ret_cov, cov_from_sd(d_t, aa) * 0.72)

            if ret_cov > 0.0:
                # Etched reticle first, then outer aperture vignette rim over it
                r0, g0, b0, a0 = rr * (ret_cov * 0.94), rg * (ret_cov * 0.94), rb * (ret_cov * 0.94), ret_cov * 0.94
                if rad >= R_vig:
                    t = clamp((rad - R_vig) / (R - R_vig))
                    vig_a = 0.65 * (t ** 2.6)
                    rim_cov = clamp((rad - (R - 2.2 * sc)) / (2.2 * sc))
                    outer_a = clamp(vig_a + (1.0 - vig_a) * smoothstep(0.0, 1.0, rim_cov))
                    pr, pg, pb, pa = over_rgba(r0, g0, b0, a0, hr, hg, hb, outer_a)
                else:
                    pr, pg, pb, pa = r0, g0, b0, a0

            # 4. Crisp pinpoint center aim dot (etched dark rim + muted brass micro-core)
            if rad < 4.5 * sc:
                dot_rim = cov_from_sd(rad - 2.1 * sc, aa)
                if dot_rim > 0.0:
                    pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, rr, rg, rb, dot_rim * 0.96)
                dot_core = cov_from_sd(rad - 1.15 * sc, aa)
                if dot_core > 0.0:
                    pr, pg, pb, pa = over_rgba(pr, pg, pb, pa, PAL_BRASS[0], PAL_BRASS[1], PAL_BRASS[2], dot_core * 0.95)

            if pa > 1e-6:
                off = row_off + x * 4
                pixels[off] = int(clamp(round(pr / pa), 0, 255))
                pixels[off + 1] = int(clamp(round(pg / pa), 0, 255))
                pixels[off + 2] = int(clamp(round(pb / pa), 0, 255))
                pixels[off + 3] = int(clamp(round(pa * 255.0), 0, 255))

    write_png(out_path, size, size, pixels, has_alpha=True)


# ---------------------------------------------------------------------------
# Asset Validation
# ---------------------------------------------------------------------------
def validate_assets(repo_root: str) -> None:
    emblem_path = os.path.join(repo_root, "packages", "misc", "modern_emblem.png")
    bg_path = os.path.join(repo_root, "packages", "misc", "modern_menu_bg.png")
    scope_path = os.path.join(repo_root, "packages", "misc", "scope.png")

    # 1. Validate emblem
    w, h, bd, ct, buf = read_png_info(emblem_path)
    assert (w, h, bd, ct) == (512, 512, 8, 6), f"emblem bad IHDR: {(w, h, bd, ct)}"
    alphas = buf[3::4]
    corner_alphas = [alphas[0], alphas[w - 1], alphas[(h - 1) * w], alphas[h * w - 1]]
    assert all(a == 0 for a in corner_alphas), f"emblem corners not transparent: {corner_alphas}"
    opaque_count = sum(1 for a in alphas if a >= 240)
    assert opaque_count > 10000, f"emblem too sparse: opaque={opaque_count}"
    print(f"[OK] modern_emblem.png: {w}x{h} RGBA, transparent corners={corner_alphas}, opaque_px={opaque_count}")

    # 2. Validate menu background
    w, h, bd, ct, buf = read_png_info(bg_path)
    assert (w, h, bd, ct) == (1920, 1080, 8, 2), f"menu_bg bad IHDR: {(w, h, bd, ct)}"
    # Verify left rail (x=0..360) stays dark (< 28 luma) for crisp white/brass text contrast
    left_max_luma = 0
    for y in range(0, h, 8):
        for x in range(0, 360, 8):
            off = (y * w + x) * 3
            luma = max(buf[off], buf[off + 1], buf[off + 2])
            if luma > left_max_luma:
                left_max_luma = luma
    assert left_max_luma <= 26, f"menu_bg left rail too bright: max={left_max_luma}"
    print(f"[OK] modern_menu_bg.png: {w}x{h} RGB, left-rail max channel={left_max_luma}")

    # 3. Validate scope
    w, h, bd, ct, buf = read_png_info(scope_path)
    assert (w, h, bd, ct) == (1024, 1024, 8, 6), f"scope bad IHDR: {(w, h, bd, ct)}"
    corners_ok = []
    for cx, cy in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1), (w // 2, 0), (0, h // 2)):
        off = (cy * w + cx) * 4
        rgba = (buf[off], buf[off + 1], buf[off + 2], buf[off + 3])
        corners_ok.append(rgba)
        assert rgba == (3, 4, 5, 255), f"scope edge {(cx, cy)} = {rgba}"
    # Verify clear glass interior sample (e.g. diagonal at r=0.18*w) has alpha=0
    sample_x, sample_y = int(w * 0.5 + w * 0.14), int(h * 0.5 + h * 0.14)
    soff = (sample_y * w + sample_x) * 4
    assert buf[soff + 3] == 0, f"scope clear glass sample not alpha=0: {buf[soff+3]}"
    # Verify center dot has high alpha
    coff = ((h // 2) * w + (w // 2)) * 4
    assert buf[coff + 3] >= 220, f"scope center dot alpha too low: {buf[coff+3]}"
    print(f"[OK] scope.png: {w}x{h} RGBA, edge=(3,4,5,255), clear_glass_a=0, center_dot_a={buf[coff+3]}")


def main() -> None:
    parser = argparse.ArgumentParser(description="Build AssaultCube Modern Tactical UI PNG assets.")
    parser.add_argument("--repo-root", default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    parser.add_argument("--validate-only", action="store_true")
    args = parser.parse_args()

    misc_dir = os.path.join(args.repo_root, "packages", "misc")
    if not args.validate_only:
        t0 = time.time()
        print("Generating packages/misc/modern_emblem.png (512x512 RGBA)...")
        build_modern_emblem(os.path.join(misc_dir, "modern_emblem.png"), size=512)
        print(f"  done in {time.time() - t0:.2f}s")

        t1 = time.time()
        print("Generating packages/misc/modern_menu_bg.png (1920x1080 RGB)...")
        build_modern_menu_bg(os.path.join(misc_dir, "modern_menu_bg.png"), width=1920, height=1080)
        print(f"  done in {time.time() - t1:.2f}s")

        t2 = time.time()
        print("Generating packages/misc/scope.png (1024x1024 RGBA)...")
        build_scope(os.path.join(misc_dir, "scope.png"), size=1024)
        print(f"  done in {time.time() - t2:.2f}s")

    validate_assets(args.repo_root)


if __name__ == "__main__":
    main()
