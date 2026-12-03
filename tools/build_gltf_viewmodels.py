#!/usr/bin/env python3
"""
Convert AssaultCube high-res MD3 weapon viewmodels into rigged, PBR-textured glTF 2.0 (.glb) assets.

Generates all 9 viewmodel packs in packages/models/weapons_glb/:
  knife.glb, pistol.glb, carbine.glb, shotgun.glb, subgun.glb,
  sniper.glb, assault.glb, grenade.glb, akimbo.glb

Each .glb includes:
  - Right-handed glTF eye-space geometry (+X right, +Y up, -Z forward) matched to AC's MD3 framing
  - Skeletal hierarchy:
      root -> {weapon, mesh_root}
      weapon -> {bolt (-> bolt_knob on sniper/carbine), hands (-> hand_r, hand_l), tag_muzzle}
  - 6 skin joints: [weapon, bolt, hands, tag_muzzle, hand_r, hand_l] with palm-centered hand pivots
  - Sculpted, anatomical gloved tactical hands + forearms UV-mapped to skin_hands.jpg
  - Rigged bolt carrier/handle/knob on sniper.glb & carbine.glb
  - Embedded JPEG albedo maps (skin_weapon.jpg & skin_hands.jpg) + procedural 64x64 PNG normal & metallic-roughness maps
  - 7 skeletal animation clips: idle, ads, fire, reload, sprint, draw, inspect
"""

import json
import math
import os
import struct
import zlib

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEAPONS_DIR = os.path.join(REPO_ROOT, "packages", "models", "weapons")
OUT_DIR = os.path.join(REPO_ROOT, "packages", "models", "weapons_glb")

# Matches AC MD3 viewmodel framing (1/16 * 1.28 * 0.14 = 0.0112 meters per raw MD3 unit)
MD3_TO_GLTF_SCALE = 0.0112
AC_TO_GLTF = 0.14


# ---------------------------------------------------------------------------
# Vector & quaternion math helpers
# ---------------------------------------------------------------------------

def v_add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def v_sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_scale(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def v_dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v_cross(a, b):
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def v_len(a):
    return math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])


def v_norm(a, fallback=(0.0, 1.0, 0.0)):
    ln = v_len(a)
    if ln < 1e-8:
        return fallback
    return (a[0] / ln, a[1] / ln, a[2] / ln)


def v_lerp(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


def deg_to_quat(yaw_deg: float, pitch_deg: float, roll_deg: float):
    """Eye-space Euler (Y-up yaw, X-right pitch, -Z roll) -> [x, y, z, w] quaternion."""
    r = math.pi / 180.0
    hy = yaw_deg * 0.5 * r
    hp = pitch_deg * 0.5 * r
    hr = roll_deg * 0.5 * r
    qy = (0.0, math.sin(hy), 0.0, math.cos(hy))
    qp = (math.sin(hp), 0.0, 0.0, math.cos(hp))
    qr = (0.0, 0.0, -math.sin(hr), math.cos(hr))

    def qmul(a, b):
        return (
            a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
            a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
            a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
            a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2],
        )

    q = qmul(qy, qmul(qp, qr))
    ln = math.sqrt(sum(c * c for c in q)) or 1.0
    return [c / ln for c in q]


# ---------------------------------------------------------------------------
# Procedural PNG & PBR map builders
# ---------------------------------------------------------------------------

def make_png_rgba(width: int, height: int, pixels_rgba: bytes) -> bytes:
    """Encode an RGBA8 buffer as a valid PNG without external dependencies."""
    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    raw_rows = bytearray()
    stride = width * 4
    for y in range(height):
        raw_rows.append(0)
        raw_rows.extend(pixels_rgba[y * stride : (y + 1) * stride])

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw_rows), 9)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")


def build_procedural_pbr_pngs(metallic_base: float, roughness_base: float, is_blade: bool = False):
    """Build subtle 64x64 brushed metal/polymer metallicRoughness (G=rough, B=metal) and tangent normal PNGs."""
    w, h = 64, 64
    mr = bytearray(w * h * 4)
    nm = bytearray(w * h * 4)

    def hash2(x: int, y: int) -> float:
        n = ((x * 374761393 + y * 668265263) ^ (x * y * 1274126177)) & 0xFFFFFFFF
        n = (n ^ (n >> 13)) * 1274126177 & 0xFFFFFFFF
        return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0

    heights = [[0.0] * w for _ in range(h)]
    for y in range(h):
        row_streak = (hash2(y, 17) - 0.5) * (0.35 if not is_blade else 0.55)
        for x in range(w):
            grain = (hash2(x, y) - 0.5) * 0.18
            heights[y][x] = row_streak + grain

    for y in range(h):
        for x in range(w):
            h_val = heights[y][x]
            dx = heights[y][(x + 1) % w] - heights[y][(x - 1) % w]
            dy = heights[(y + 1) % h][x] - heights[(y - 1) % h][x]
            strength = 0.28 if not is_blade else 0.42
            nx = -dx * strength
            ny = -dy * strength
            nz = 1.0
            inv = 1.0 / math.sqrt(nx * nx + ny * ny + nz * nz)

            idx = (y * w + x) * 4
            nm[idx + 0] = max(0, min(255, int((nx * inv * 0.5 + 0.5) * 255.0)))
            nm[idx + 1] = max(0, min(255, int((ny * inv * 0.5 + 0.5) * 255.0)))
            nm[idx + 2] = max(0, min(255, int((nz * inv * 0.5 + 0.5) * 255.0)))
            nm[idx + 3] = 255

            r_mod = max(0.08, min(1.0, roughness_base + h_val * 0.16))
            m_mod = max(0.0, min(1.0, metallic_base + h_val * 0.08))
            mr[idx + 0] = 255
            mr[idx + 1] = int(r_mod * 255.0)
            mr[idx + 2] = int(m_mod * 255.0)
            mr[idx + 3] = 255

    return make_png_rgba(w, h, bytes(mr)), make_png_rgba(w, h, bytes(nm))


# ---------------------------------------------------------------------------
# MD3 Loader
# ---------------------------------------------------------------------------

def decode_md3_normal(encoded: int):
    lat = ((encoded >> 8) & 0xFF) * (2.0 * math.pi / 255.0)
    lng = (encoded & 0xFF) * (2.0 * math.pi / 255.0)
    mx = math.cos(lat) * math.sin(lng)
    my = math.sin(lat) * math.sin(lng)
    mz = math.cos(lng)
    # MD3 (mx, my, mz) -> glTF (+mx, +mz, -my)
    gx, gy, gz = mx, mz, -my
    ln = math.sqrt(gx * gx + gy * gy + gz * gz) or 1.0
    return (gx / ln, gy / ln, gz / ln)


def parse_md3_frame0(md3_path: str):
    """Parse IDP3 v15 MD3 frame 0 meshes and tag_muzzle into glTF eye-space coordinates."""
    with open(md3_path, "rb") as f:
        hdr = f.read(108)
        magic, ver, _name, _flags, _nf, ntags, nmeshes, _ns, _ofsf, ofst, ofsm, _ofse = struct.unpack("<4si64siiiiiiiii", hdr)
        if magic != b"IDP3" or ver != 15:
            raise ValueError(f"Unsupported MD3 header in {md3_path}: {magic} v{ver}")

        muzzle = None
        if ntags > 0:
            f.seek(ofst)
            for _ in range(ntags):
                t = f.read(112)
                tname = t[:64].split(b"\x00", 1)[0].decode("latin1")
                px, py, pz = struct.unpack("<3f", t[64:76])
                if tname == "tag_muzzle":
                    muzzle = (px * MD3_TO_GLTF_SCALE, pz * MD3_TO_GLTF_SCALE, -py * MD3_TO_GLTF_SCALE)

        meshes = []
        seen_sigs = set()
        mo = ofsm
        for _ in range(nmeshes):
            f.seek(mo)
            mh = f.read(108)
            _mid, mname_b, _mf, _mnf, _mns, mnv, mnt, ot, _os, ouv, ov, msz = struct.unpack("<4s64siiiiiiiiii", mh)
            mname = mname_b.split(b"\x00", 1)[0].decode("latin1").lower()
            if mnv <= 0 or mnt <= 0:
                mo += msz
                continue

            f.seek(mo + ov)
            positions = []
            normals = []
            for _ in range(mnv):
                vx, vy, vz, vn = struct.unpack("<3hh", f.read(8))
                mx, my, mz = vx / 64.0, vy / 64.0, vz / 64.0
                positions.append((mx * MD3_TO_GLTF_SCALE, mz * MD3_TO_GLTF_SCALE, -my * MD3_TO_GLTF_SCALE))
                normals.append(decode_md3_normal(vn))

            f.seek(mo + ouv)
            uvs = [struct.unpack("<2f", f.read(8)) for _ in range(mnv)]

            f.seek(mo + ot)
            indices = []
            for _ in range(mnt):
                i0, i1, i2 = struct.unpack("<3i", f.read(12))
                p0, p1, p2 = positions[i0], positions[i1], positions[i2]
                e1 = (p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2])
                e2 = (p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2])
                gn = (
                    e1[1] * e2[2] - e1[2] * e2[1],
                    e1[2] * e2[0] - e1[0] * e2[2],
                    e1[0] * e2[1] - e1[1] * e2[0],
                )
                vn_sum = (
                    normals[i0][0] + normals[i1][0] + normals[i2][0],
                    normals[i0][1] + normals[i1][1] + normals[i2][1],
                    normals[i0][2] + normals[i1][2] + normals[i2][2],
                )
                dot = gn[0] * vn_sum[0] + gn[1] * vn_sum[1] + gn[2] * vn_sum[2]
                if dot < 0.0:
                    indices.extend([i0, i2, i1])
                else:
                    indices.extend([i0, i1, i2])

            # Deduplicate identical weapon meshes (e.g., carbine/tris_high.md3 has two identical weapon meshes)
            sig = (mname, len(positions), len(indices), positions[0], positions[-1])
            if sig not in seen_sigs:
                seen_sigs.add(sig)
                meshes.append({
                    "name": mname,
                    "positions": positions,
                    "normals": normals,
                    "uvs": uvs,
                    "indices": indices,
                })
            mo += msz

        return meshes, muzzle


# ---------------------------------------------------------------------------
# Mesh accumulation & smooth normal computation
# ---------------------------------------------------------------------------

class MeshBuilder:
    """Accumulates triangulated sub-parts with outward winding verification and welded smooth normals."""

    def __init__(self, name: str, joint_id: int, is_hands: bool = True):
        self.name = name
        self.joint_id = joint_id
        self.is_hands = is_hands
        self.positions = []
        self.uvs = []
        self.indices = []
        self.expected_normals = []

    def add_loft(self, ring_pts_list, ring_uvs_list, ring_centers, cap_start=False, cap_end=False):
        """
        Loft a closed ring sequence with N+1 seam vertices per ring (ring[N] == ring[0] pos, distinct UV).
        Verifies outward winding relative to ring_centers and optionally caps start/end.
        """
        n_rings = len(ring_pts_list)
        n_cols = len(ring_pts_list[0])
        base = len(self.positions)

        for r in range(n_rings):
            c = ring_centers[r]
            for j in range(n_cols):
                p = ring_pts_list[r][j]
                self.positions.append(p)
                self.uvs.append(ring_uvs_list[r][j])
                self.expected_normals.append(v_norm(v_sub(p, c), (0.0, 1.0, 0.0)))

        def add_tri_outward(ia, ib, ic, hint_n):
            pa, pb, pc = self.positions[ia], self.positions[ib], self.positions[ic]
            gn = v_cross(v_sub(pb, pa), v_sub(pc, pa))
            if v_len(gn) < 1e-12:
                return
            if v_dot(gn, hint_n) < 0.0:
                self.indices.extend([ia, ic, ib])
            else:
                self.indices.extend([ia, ib, ic])

        for r in range(n_rings - 1):
            for j in range(n_cols - 1):
                i00 = base + r * n_cols + j
                i10 = base + (r + 1) * n_cols + j
                i11 = base + (r + 1) * n_cols + (j + 1)
                i01 = base + r * n_cols + (j + 1)
                h0 = v_add(self.expected_normals[i00], self.expected_normals[i11])
                add_tri_outward(i00, i10, i11, h0)
                add_tri_outward(i00, i11, i01, h0)

        if cap_start:
            c0 = ring_centers[0]
            t_dir = v_norm(v_sub(ring_centers[0], ring_centers[1]))
            c_idx = len(self.positions)
            self.positions.append(c0)
            uv_avg = (
                sum(u[0] for u in ring_uvs_list[0][:-1]) / max(1, n_cols - 1),
                sum(u[1] for u in ring_uvs_list[0][:-1]) / max(1, n_cols - 1),
            )
            self.uvs.append(uv_avg)
            self.expected_normals.append(t_dir)
            for j in range(n_cols - 1):
                add_tri_outward(c_idx, base + j + 1, base + j, t_dir)

        if cap_end:
            c1 = ring_centers[-1]
            t_dir = v_norm(v_sub(ring_centers[-1], ring_centers[-2]))
            c_idx = len(self.positions)
            self.positions.append(c1)
            uv_avg = (
                sum(u[0] for u in ring_uvs_list[-1][:-1]) / max(1, n_cols - 1),
                sum(u[1] for u in ring_uvs_list[-1][:-1]) / max(1, n_cols - 1),
            )
            self.uvs.append(uv_avg)
            self.expected_normals.append(t_dir)
            r_off = base + (n_rings - 1) * n_cols
            for j in range(n_cols - 1):
                add_tri_outward(c_idx, r_off + j, r_off + j + 1, t_dir)

    def add_sphere_cap(self, center, axis_dir, axis_n, axis_b, radius, n_lat, n_lon, uv_rect):
        """Add a smooth rounded fingertip dome starting from the last ring plane and closing to tip."""
        rings = []
        uvs = []
        centers = []
        u0, v0, u1, v1 = uv_rect
        for i in range(n_lat + 1):
            phi = (math.pi * 0.5) * (i / n_lat)
            r_ring = max(1e-4, radius * math.cos(phi))
            c_ring = v_add(center, v_scale(axis_dir, radius * math.sin(phi)))
            centers.append(center)
            ring_p = []
            ring_u = []
            for j in range(n_lon + 1):
                th = 2.0 * math.pi * (j / n_lon)
                pt = v_add(c_ring, v_add(v_scale(axis_n, r_ring * math.cos(th)), v_scale(axis_b, r_ring * math.sin(th))))
                ring_p.append(pt)
                t_u = i / n_lat
                t_v = 0.5 + 0.5 * math.sin(th)
                ring_u.append((u0 + (u1 - u0) * t_u, v0 + (v1 - v0) * t_v))
            rings.append(ring_p)
            uvs.append(ring_u)
        self.add_loft(rings, uvs, centers, cap_start=False, cap_end=False)

    def finalize(self):
        """Compute smooth area-weighted vertex normals welded by quantized position."""
        weld_accum = {}
        for t in range(0, len(self.indices), 3):
            i0, i1, i2 = self.indices[t], self.indices[t + 1], self.indices[t + 2]
            p0, p1, p2 = self.positions[i0], self.positions[i1], self.positions[i2]
            gn = v_cross(v_sub(p1, p0), v_sub(p2, p0))  # magnitude = 2 * triangle area
            for idx in (i0, i1, i2):
                p = self.positions[idx]
                key = (round(p[0], 5), round(p[1], 5), round(p[2], 5))
                prev = weld_accum.get(key, (0.0, 0.0, 0.0))
                weld_accum[key] = v_add(prev, gn)

        normals = []
        for idx, p in enumerate(self.positions):
            key = (round(p[0], 5), round(p[1], 5), round(p[2], 5))
            n = weld_accum.get(key, self.expected_normals[idx])
            normals.append(v_norm(n, self.expected_normals[idx]))

        return {
            "name": self.name,
            "joint_id": self.joint_id,
            "is_hands": self.is_hands,
            "positions": self.positions,
            "normals": normals,
            "uvs": self.uvs,
            "indices": self.indices,
        }


# ---------------------------------------------------------------------------
# Rigged bolt builder for sniper & carbine
# ---------------------------------------------------------------------------

def build_bolt_mesh(z_shift: float = 0.0) -> dict:
    """
    Build the 328-tri rigged bolt carrier + rear shroud + angled stem + spherical knob
    weighted to joint 1 ('bolt'), matching sniper/carbine receiver geometry.
    """
    mb = MeshBuilder("bolt", joint_id=1, is_hands=False)

    def add_cylinder(p0, p1, r0, r1, sides, uv_rect, cap0=True, cap1=True):
        axis = v_norm(v_sub(p1, p0))
        ref = (0.0, 1.0, 0.0) if abs(axis[1]) < 0.9 else (1.0, 0.0, 0.0)
        ax_n = v_norm(v_cross(ref, axis))
        ax_b = v_norm(v_cross(axis, ax_n))
        u0, v0, u1, v1 = uv_rect
        rings, uvs, centers = [], [], []
        for r_idx, (c, rad) in enumerate([(p0, r0), (p1, r1)]):
            centers.append(c)
            rp, ru = [], []
            for j in range(sides + 1):
                th = 2.0 * math.pi * (j / sides)
                pt = v_add(c, v_add(v_scale(ax_n, rad * math.cos(th)), v_scale(ax_b, rad * math.sin(th))))
                rp.append(pt)
                ru.append((u0 + (u1 - u0) * (r_idx), v0 + (v1 - v0) * (j / sides)))
            rings.append(rp)
            uvs.append(ru)
        mb.add_loft(rings, uvs, centers, cap_start=cap0, cap_end=cap1)

    # 1) Main bolt carrier cylinder (rear face at -0.133 is flush inside shroud collar, omit hidden rear cap)
    add_cylinder(
        (0.0643, -0.0765, -0.1970 + z_shift),
        (0.0643, -0.0765, -0.1330 + z_shift),
        0.0066, 0.0066, 12, (0.065, 0.440, 0.115, 0.620), True, False,
    )
    # 2) Rear bolt shroud collar
    add_cylinder(
        (0.0643, -0.0765, -0.1330 + z_shift),
        (0.0643, -0.0765, -0.1230 + z_shift),
        0.0074, 0.0062, 12, (0.480, 0.720, 0.560, 0.800), True, True,
    )
    # 3) Angled bolt handle stem
    add_cylinder(
        (0.0698, -0.0770, -0.1460 + z_shift),
        (0.0918, -0.0825, -0.1380 + z_shift),
        0.0024, 0.0020, 10, (0.065, 0.440, 0.115, 0.620), True, True,
    )
    # 4) Spherical bolt knob
    kc = (0.0933, -0.0835, -0.1370 + z_shift)
    kr = 0.0050
    n_lat, n_lon = 8, 12
    rings, uvs, centers = [], [], []
    for i in range(n_lat + 1):
        phi = -0.5 * math.pi + math.pi * (i / n_lat)
        rr = max(1e-4, kr * math.cos(phi))
        yy = kc[1] + kr * math.sin(phi)
        centers.append(kc)
        rp, ru = [], []
        for j in range(n_lon + 1):
            th = 2.0 * math.pi * (j / n_lon)
            rp.append((kc[0] + rr * math.cos(th), yy, kc[2] + rr * math.sin(th)))
            ru.append((0.480 + 0.080 * (j / n_lon), 0.720 + 0.080 * (i / n_lat)))
        rings.append(rp)
        uvs.append(ru)
    mb.add_loft(rings, uvs, centers, cap_start=False, cap_end=False)

    return mb.finalize()


# ---------------------------------------------------------------------------
# Anatomical sculpted gloved tactical hand + forearm builder
# ---------------------------------------------------------------------------

def catmull_rom(p0, p1, p2, p3, t: float):
    t2 = t * t
    t3 = t2 * t
    return tuple(
        0.5 * (
            (2.0 * p1[k])
            + (-p0[k] + p2[k]) * t
            + (2.0 * p0[k] - 5.0 * p1[k] + 4.0 * p2[k] - p3[k]) * t2
            + (-p0[k] + 3.0 * p1[k] - 3.0 * p2[k] + p3[k]) * t3
        )
        for k in range(3)
    )


def parallel_transport_frames(pts, init_up):
    """Compute twist-free (T, N, B) frames along a polyline where N starts near init_up."""
    n_pts = len(pts)
    frames = []
    t0 = v_norm(v_sub(pts[1], pts[0]))
    b0 = v_norm(v_cross(t0, init_up))
    n0 = v_norm(v_cross(b0, t0))
    frames.append((t0, n0, b0))

    for i in range(1, n_pts):
        if i < n_pts - 1:
            ti = v_norm(v_sub(pts[i + 1], pts[i - 1]))
        else:
            ti = v_norm(v_sub(pts[i], pts[i - 1]))
        prev_t, prev_n, prev_b = frames[-1]
        # Project previous N perpendicular to new T
        n_proj = v_sub(prev_n, v_scale(ti, v_dot(prev_n, ti)))
        if v_len(n_proj) < 1e-6:
            ni = prev_n
        else:
            ni = v_norm(n_proj)
        bi = v_norm(v_cross(ti, ni))
        frames.append((ti, ni, bi))
    return frames


def build_sculpted_hand(name: str, joint_id: int, cfg: dict) -> dict:
    """
    Build a smooth, anatomical gloved tactical hand + wrist strap + camo forearm sleeve,
    UV-mapped cleanly to skin_hands.jpg.

    cfg fields:
      side: +1 (right) or -1 (left)
      palm_center: (x, y, z) grasp center
      fwd_dir: (x, y, z) wrist -> knuckles direction
      dorsal_dir: (x, y, z) out of back of hand (+dorsal)
      elbow_pos: (x, y, z) rear forearm end
      wrist_offset: float (distance behind palm_center along -fwd_dir, default 0.036)
      palm_width: float (half-width at knuckles, default 0.025)
      palm_thick: float (half-thickness dorso-palmar, default 0.0115)
      palm_cup: float (concave palm cupping depth, default 0.004)
      palm_arch_deg: float (forward curve of palm toward palmar side, default 12.0)
      fingers: list of 4 tuples (splay_deg, mcp_deg, pip_deg, dip_deg) for [index, middle, ring, pinky]
      thumb: tuple (yaw_deg, pitch_deg, ip_deg)
    """
    mb = MeshBuilder(name, joint_id=joint_id, is_hands=True)
    side = cfg["side"]
    palm_c = cfg["palm_center"]
    fwd = v_norm(cfg["fwd_dir"])
    dorsal = v_norm(v_sub(cfg["dorsal_dir"], v_scale(fwd, v_dot(cfg["dorsal_dir"], fwd))))
    # radial_dir points toward thumb for both right (side=+1) and left (side=-1) hands
    radial = v_norm(v_scale(v_cross(dorsal, fwd), side))

    wrist_dist = cfg.get("wrist_offset", 0.030)
    wrist_pos = v_sub(palm_c, v_scale(fwd, wrist_dist))
    elbow_pos = cfg["elbow_pos"]

    # ------------------------------------------------------------------
    # 1. Forearm sleeve: smooth curved loft from elbow_pos -> wrist_pos
    # ------------------------------------------------------------------
    arm_dir = v_norm(v_sub(wrist_pos, elbow_pos))
    arm_len = v_len(v_sub(wrist_pos, elbow_pos))
    # Slight natural anatomical bow outward/downward
    mid_arm = v_add(
        v_lerp(elbow_pos, wrist_pos, 0.45),
        v_add(v_scale(radial, -0.012), v_scale(dorsal, -0.006)),
    )
    p_end = v_add(wrist_pos, v_scale(fwd, 0.006))  # tuck 6mm inside wrist strap
    p_pre = v_sub(elbow_pos, v_scale(arm_dir, arm_len * 0.3))
    p_post = v_add(p_end, v_scale(fwd, 0.03))

    n_arm_rings = 7
    n_arm_seg = 14
    arm_pts = []
    for i in range(n_arm_rings):
        t = i / (n_arm_rings - 1)
        if t < 0.5:
            pt = catmull_rom(p_pre, elbow_pos, mid_arm, p_end, t * 2.0)
        else:
            pt = catmull_rom(elbow_pos, mid_arm, p_end, p_post, (t - 0.5) * 2.0)
        arm_pts.append(pt)

    arm_frames = parallel_transport_frames(arm_pts, dorsal)
    slv_rings, slv_uvs = [], []
    for i in range(n_arm_rings):
        t = i / (n_arm_rings - 1)
        _ti, ni, bi = arm_frames[i]
        # Forearm muscle taper: wider near elbow/mid-forearm, tapered at wrist cuff
        r_lat = 0.034 * (1.0 - 0.36 * t) + 0.004 * math.sin(math.pi * t)
        r_dor = 0.028 * (1.0 - 0.44 * t) + 0.003 * math.sin(math.pi * t)
        # Subtle sleeve cloth crease
        crease = 1.0 + 0.025 * math.sin(t * math.pi * 4.0)
        rp, ru = [], []
        for j in range(n_arm_seg + 1):
            frac = j / n_arm_seg
            th = 2.0 * math.pi * frac
            # Subtle fabric wrinkle around circumference
            wrinkle = crease + 0.020 * math.sin(th * 3.0 + t * 4.0)
            pt = v_add(
                arm_pts[i],
                v_add(
                    v_scale(ni, r_dor * wrinkle * math.cos(th)),
                    v_scale(bi, r_lat * wrinkle * math.sin(th)),
                ),
            )
            rp.append(pt)
            # Mirror u symmetrically so seam has zero visible texture jump
            u_tri = 1.0 - abs(2.0 * frac - 1.0)
            u = 0.645 + 0.320 * u_tri
            v = 0.975 - 0.490 * t
            ru.append((u, v))
        slv_rings.append(rp)
        slv_uvs.append(ru)
    mb.add_loft(slv_rings, slv_uvs, arm_pts, cap_start=True, cap_end=False)

    # ------------------------------------------------------------------
    # 2. Tactical Wrist Strap (raised velcro cuff around wrist_pos)
    # ------------------------------------------------------------------
    strap_centers = [
        v_sub(wrist_pos, v_scale(fwd, 0.008)),
        wrist_pos,
        v_add(wrist_pos, v_scale(fwd, 0.008)),
    ]
    strap_r_lat = [0.0235, 0.0252, 0.0232]
    strap_r_dor = [0.0155, 0.0170, 0.0152]
    st_rings, st_uvs = [], []
    for i in range(3):
        rp, ru = [], []
        for j in range(n_arm_seg + 1):
            frac = j / n_arm_seg
            th = 2.0 * math.pi * frac
            pt = v_add(
                strap_centers[i],
                v_add(
                    v_scale(dorsal, strap_r_dor[i] * math.cos(th)),
                    v_scale(radial, strap_r_lat[i] * math.sin(th)),
                ),
            )
            rp.append(pt)
            u = 0.02 + 0.68 * (1.0 - abs(2.0 * frac - 1.0))
            v = 0.145 - 0.125 * (i / 2.0)
            ru.append((u, v))
        st_rings.append(rp)
        st_uvs.append(ru)
    mb.add_loft(st_rings, st_uvs, strap_centers, cap_start=True, cap_end=True)

    # ------------------------------------------------------------------
    # 3. Sculpted Palm / Metacarpal Shell
    # ------------------------------------------------------------------
    palm_len = cfg.get("palm_len", 0.056)
    pw = cfg.get("palm_width", 0.0225)
    pt_h = cfg.get("palm_thick", 0.0105)
    cup = cfg.get("palm_cup", 0.0040)
    arch_rad = math.radians(cfg.get("palm_arch_deg", 14.0))

    n_palm_rings = 6
    n_palm_seg = 14
    palm_centers = []
    palm_frames = []
    for i in range(n_palm_rings):
        s = i / (n_palm_rings - 1)
        ang = arch_rad * s
        # Curve palm center smoothly toward palmar (-dorsal) side as s -> 1
        d_fwd = math.cos(ang * 0.5) * (palm_len * s)
        d_pal = -math.sin(ang * 0.5) * (palm_len * s * 0.55)
        c = v_add(wrist_pos, v_add(v_scale(fwd, d_fwd), v_scale(dorsal, d_pal)))
        palm_centers.append(c)

        f_local = v_norm(v_add(v_scale(fwd, math.cos(ang)), v_scale(dorsal, -math.sin(ang))))
        d_local = v_norm(v_add(v_scale(dorsal, math.cos(ang)), v_scale(fwd, math.sin(ang))))
        palm_frames.append((f_local, d_local))

    pm_rings, pm_uvs = [], []
    for i in range(n_palm_rings):
        s = i / (n_palm_rings - 1)
        f_loc, d_loc = palm_frames[i]
        # Width swells over thenar eminence and across knuckles
        hw = pw * (0.86 + 0.22 * math.sin(math.pi * s) + 0.14 * s)
        ht = pt_h * (1.22 - 0.28 * s)
        # Shift center slightly toward thumb side at s ~ 0.35 (thenar pad)
        thenar_shift = 0.003 * math.sin(math.pi * s)

        rp, ru = [], []
        for j in range(n_palm_seg + 1):
            frac = j / n_palm_seg
            th = 2.0 * math.pi * frac
            ct = math.cos(th)  # +1 dorsal, -1 palmar
            st = math.sin(th)  # +1 radial (thumb), -1 ulnar (pinky)

            # Transverse cupping: palm hollows slightly in center, dorsal arches + knuckle bumps near s=1
            cup_disp = -cup * math.sin(math.pi * s) * (1.0 - 0.6 * st * st) if ct < 0 else (0.0025 * math.sin(math.pi * s))
            knuckle_bump = 0.0
            if s > 0.72 and ct > 0.3:
                knuckle_bump = 0.0018 * ((s - 0.72) / 0.28) * (0.5 + 0.5 * math.cos(st * math.pi * 4.0))

            # Extra fullness on radial palmar side (thenar pad)
            thenar_bulge = 0.0032 * math.exp(-((s - 0.36) / 0.22) ** 2) * max(0.0, st) * max(0.0, -ct + 0.4)

            off_rad = hw * st + thenar_shift
            off_dor = (ht + knuckle_bump + thenar_bulge) * ct + cup_disp
            pt = v_add(palm_centers[i], v_add(v_scale(radial, off_rad), v_scale(d_loc, off_dor)))
            rp.append(pt)

            # Clean UV split between dorsal glove back and palmar glove patch
            w_norm = 0.5 - 0.5 * st  # 0=thumb/top, 1=pinky/bottom
            if ct >= 0.0:
                u = 0.07 + 0.29 * s
                v = 0.24 + 0.32 * w_norm
            else:
                u = 0.54 - 0.21 * s
                v = 0.63 + 0.30 * w_norm
            ru.append((u, v))
        pm_rings.append(rp)
        pm_uvs.append(ru)
    mb.add_loft(pm_rings, pm_uvs, palm_centers, cap_start=True, cap_end=True)

    # ------------------------------------------------------------------
    # 4. 4 Articulated Gloved Fingers (Index, Middle, Ring, Pinky)
    # ------------------------------------------------------------------
    knuckle_c = palm_centers[-1]
    knuckle_f, knuckle_d = palm_frames[-1]

    finger_specs = [
        # (name, w_frac, u_back_off, r_base, phalanx_lens, dorsal_v_band, palm_v_band)
        ("index",  +0.72,  0.000, 0.0049, (0.017, 0.011, 0.009), (0.275, 0.335), (0.610, 0.670)),
        ("middle", +0.24, +0.002, 0.0050, (0.019, 0.012, 0.009), (0.355, 0.415), (0.685, 0.745)),
        ("ring",   -0.24, +0.001, 0.0047, (0.017, 0.011, 0.009), (0.435, 0.495), (0.760, 0.820)),
        ("pinky",  -0.72, -0.003, 0.0042, (0.014, 0.010, 0.008), (0.515, 0.575), (0.835, 0.895)),
    ]
    finger_poses = cfg.get("fingers", [
        (3.0, 32.0, 42.0, 28.0),
        (0.0, 46.0, 56.0, 36.0),
        (-2.0, 52.0, 62.0, 40.0),
        (-5.0, 58.0, 66.0, 42.0),
    ])

    n_f_seg = 8
    for f_idx, (fname, w_frac, u_off, r0, lens, dv_band, pv_band) in enumerate(finger_specs):
        splay_deg, mcp_deg, pip_deg, dip_deg = finger_poses[f_idx]
        # Start slightly embedded inside knuckle ridge
        base_pos = v_add(
            knuckle_c,
            v_add(
                v_scale(radial, w_frac * pw * 1.05),
                v_add(v_scale(knuckle_f, u_off - 0.004), v_scale(knuckle_d, 0.001 * (1.0 - w_frac * w_frac))),
            ),
        )

        # Rotate finger plane by splay around knuckle_d
        sp = math.radians(splay_deg * side)
        f0 = v_norm(v_add(v_scale(knuckle_f, math.cos(sp)), v_scale(radial, math.sin(sp) * side)))
        r0_dir = v_norm(v_cross(knuckle_d, f0))
        d0 = v_norm(v_cross(f0, r0_dir))

        def rot_in_fd(f_v, d_v, deg):
            a = math.radians(deg)
            ca, sa = math.cos(a), math.sin(a)
            # positive curl bends toward palmar (-d0)
            fn = v_norm(v_add(v_scale(f_v, ca), v_scale(d_v, -sa)))
            dn = v_norm(v_add(v_scale(d_v, ca), v_scale(f_v, sa)))
            return fn, dn

        f1, d1 = rot_in_fd(f0, d0, mcp_deg)
        f2, d2 = rot_in_fd(f1, d1, pip_deg)
        f3, d3 = rot_in_fd(f2, d2, dip_deg)

        p0 = base_pos
        p1 = v_add(p0, v_scale(f1, lens[0] * 0.5))
        p2 = v_add(p0, v_scale(f1, lens[0]))
        p3 = v_add(p2, v_scale(f2, lens[1] * 0.5))
        p4 = v_add(p2, v_scale(f2, lens[1]))
        p5 = v_add(p4, v_scale(f3, lens[2]))

        f_pts = [p0, p1, p2, p3, p4, p5]
        f_dirs_d = [d1, d1, v_norm(v_add(d1, d2)), d2, v_norm(v_add(d2, d3)), d3]
        f_rads = [r0 * 1.05, r0 * 0.94, r0 * 0.98, r0 * 0.86, r0 * 0.88, r0 * 0.74]

        f_rings, f_uvs = [], []
        for k in range(len(f_pts)):
            fk_t = f_dirs_d[k]
            fk_side = v_norm(v_cross(fk_t, f1 if k < 2 else (f2 if k < 4 else f3)))
            rp, ru = [], []
            s_f = k / (len(f_pts) - 1)
            for j in range(n_f_seg + 1):
                th = 2.0 * math.pi * (j / n_f_seg)
                ct = math.cos(th)
                st = math.sin(th)
                pt = v_add(
                    f_pts[k],
                    v_add(
                        v_scale(fk_t, f_rads[k] * 0.90 * ct),
                        v_scale(fk_side, f_rads[k] * 1.04 * st),
                    ),
                )
                rp.append(pt)
                if ct >= 0.0:
                    u = 0.36 + 0.28 * s_f
                    v = dv_band[0] + (dv_band[1] - dv_band[0]) * (0.5 + 0.5 * st)
                else:
                    u = 0.33 - 0.28 * s_f
                    v = pv_band[0] + (pv_band[1] - pv_band[0]) * (0.5 + 0.5 * st)
                ru.append((u, v))
            f_rings.append(rp)
            f_uvs.append(ru)
        mb.add_loft(f_rings, f_uvs, f_pts, cap_start=True, cap_end=False)

        # Rounded fingertip cap
        fk_side_end = v_norm(v_cross(d3, f3))
        mb.add_sphere_cap(
            p5, f3, d3, fk_side_end,
            f_rads[-1] * 0.92, n_lat=2, n_lon=n_f_seg,
            uv_rect=(0.035, pv_band[0], 0.085, pv_band[1]),
        )

    # ------------------------------------------------------------------
    # 5. Articulated Thumb
    # ------------------------------------------------------------------
    t_yaw_deg, t_pitch_deg, t_ip_deg = cfg.get("thumb", (28.0, 22.0, 24.0))
    # Emerges from radial thenar side around s = 0.38 of palm
    t_base_c = v_lerp(wrist_pos, palm_centers[2], 0.85)
    t_p0 = v_add(t_base_c, v_add(v_scale(radial, pw * 0.72), v_scale(dorsal, -0.002)))

    ya = math.radians(t_yaw_deg)
    pa = math.radians(t_pitch_deg)
    # yaw_deg > 0 abducts thumb toward radial (+radial) and slightly dorsal; pitch_deg > 0 lifts toward dorsal (+dorsal)
    tf1 = v_norm(v_add(
        v_scale(fwd, math.cos(ya) * math.cos(pa)),
        v_add(v_scale(radial, math.sin(ya)), v_scale(dorsal, math.sin(pa))),
    ))
    td1 = v_norm(v_sub(dorsal, v_scale(tf1, v_dot(dorsal, tf1))))
    # IP bend curls thumb inward/across palm (-radial & slightly palmar)
    ia = math.radians(t_ip_deg)
    inward = v_norm(v_add(v_scale(radial, -0.75), v_scale(td1, -0.65)))
    tf2 = v_norm(v_add(v_scale(tf1, math.cos(ia)), v_scale(inward, math.sin(ia))))
    td2 = v_norm(v_sub(td1, v_scale(tf2, v_dot(td1, tf2))))

    t_p1 = v_add(t_p0, v_scale(tf1, 0.015))
    t_p2 = v_add(t_p0, v_scale(tf1, 0.028))
    t_p3 = v_add(t_p2, v_scale(tf2, 0.014))
    t_p4 = v_add(t_p2, v_scale(tf2, 0.025))

    t_pts = [t_p0, t_p1, t_p2, t_p3, t_p4]
    t_ds = [td1, td1, v_norm(v_add(td1, td2)), td2, td2]
    t_fs = [tf1, tf1, v_norm(v_add(tf1, tf2)), tf2, tf2]
    t_rads = [0.0080, 0.0070, 0.0068, 0.0060, 0.0052]

    t_rings, t_uvs = [], []
    for k in range(len(t_pts)):
        td_k = t_ds[k]
        ts_k = v_norm(v_cross(td_k, t_fs[k]))
        rp, ru = [], []
        s_t = k / (len(t_pts) - 1)
        for j in range(n_f_seg + 1):
            th = 2.0 * math.pi * (j / n_f_seg)
            ct = math.cos(th)
            st = math.sin(th)
            pt = v_add(
                t_pts[k],
                v_add(
                    v_scale(td_k, t_rads[k] * 0.90 * ct),
                    v_scale(ts_k, t_rads[k] * 1.05 * st),
                ),
            )
            rp.append(pt)
            if ct >= 0.0:
                u = 0.22 + 0.12 * s_t
                v = 0.20 + 0.07 * (0.5 + 0.5 * st)
            else:
                u = 0.49 - 0.14 * s_t
                v = 0.68 + 0.12 * (0.5 + 0.5 * st)
            ru.append((u, v))
        t_rings.append(rp)
        t_uvs.append(ru)
    mb.add_loft(t_rings, t_uvs, t_pts, cap_start=True, cap_end=False)

    ts_end = v_norm(v_cross(td2, tf2))
    mb.add_sphere_cap(
        t_p4, tf2, td2, ts_end,
        t_rads[-1] * 0.92, n_lat=2, n_lon=n_f_seg,
        uv_rect=(0.35, 0.70, 0.42, 0.78),
    )

    return mb.finalize()


# ---------------------------------------------------------------------------
# Skeletal animation clips
# ---------------------------------------------------------------------------

def smoothstep01(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def smootherstep01(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0)


def sample_beat_curve(duration: float, beats: list, base_pos: list, n_grid: int = 21):
    """
    Sample a list of eased beat keyframes [(t_norm, (dx, dy, dz), (yaw, pitch, roll)), ...]
    onto a dense timeline that includes both uniform grid samples and exact beat timestamps.
    """
    u_set = {round(i / max(1, n_grid - 1), 6) for i in range(n_grid)}
    for b in beats:
        u_set.add(round(b[0], 6))
    u_list = sorted(u_set)

    times = [round(u * duration, 5) for u in u_list]
    positions = []
    rotations = []

    for u in u_list:
        if u <= beats[0][0]:
            pos_off, ang = beats[0][1], beats[0][2]
        elif u >= beats[-1][0]:
            pos_off, ang = beats[-1][1], beats[-1][2]
        else:
            idx = 0
            while idx + 1 < len(beats) and u > beats[idx + 1][0]:
                idx += 1
            u0, p0, a0 = beats[idx]
            u1, p1, a1 = beats[idx + 1]
            span = max(1e-6, u1 - u0)
            s = smootherstep01((u - u0) / span)
            pos_off = (
                p0[0] + (p1[0] - p0[0]) * s,
                p0[1] + (p1[1] - p0[1]) * s,
                p0[2] + (p1[2] - p0[2]) * s,
            )
            ang = (
                a0[0] + (a1[0] - a0[0]) * s,
                a0[1] + (a1[1] - a0[1]) * s,
                a0[2] + (a1[2] - a0[2]) * s,
            )
        positions.append([base_pos[0] + pos_off[0], base_pos[1] + pos_off[1], base_pos[2] + pos_off[2]])
        rotations.append(deg_to_quat(ang[0], ang[1], ang[2]))

    return times, positions, rotations


def build_clips(spec: dict):
    """
    Generate all 7 skeletal animation clips (idle, ads, fire, reload, sprint, draw, inspect).
    NOTE: hand_r and hand_l stay unkeyed here so C++ gltf_viewmodel.cpp can drive them
    independently (bolt cycling, reload mag/pump/pin choreography, grenade cook/throw)
    without double-transforms.
    """
    wname = spec["name"]
    hx, hy, hz = spec["hip"]
    hip_t = [
        (0.02 + hx) * AC_TO_GLTF,
        (-0.06 + hz) * AC_TO_GLTF,
        -(0.08 + hy) * AC_TO_GLTF,
    ]
    ax, ay, az = spec["ads_pos"]
    ads_t = [
        (0.02 + ax) * AC_TO_GLTF,
        (-0.06 + az) * AC_TO_GLTF,
        -(0.08 + ay) * AC_TO_GLTF,
    ]
    ayaw, apitch, aroll = spec["ads_ang"]
    ads_r = deg_to_quat(ayaw, apitch, aroll)
    idle_r = deg_to_quat(0.0, 0.0, 0.0)
    bolt_base = spec.get("bolt_pivot")

    def make_clip(name: str, channels: list):
        return {"name": name, "channels": channels}

    def bolt_off(dx, dy, dz):
        return [bolt_base[0] + dx, bolt_base[1] + dy, bolt_base[2] + dz]

    # 1. Idle breathing loop (3.2s, 25 dense periodic samples with figure-8 sway)
    idle_dur = 3.2
    idle_scale = 0.80 if wname in ("pistol", "subgun", "akimbo") else (0.85 if wname in ("knife", "grenade") else 1.0)
    n_idle = 25
    idle_times, idle_pos, idle_rot = [], [], []
    for i in range(n_idle):
        u = i / (n_idle - 1)
        ph = 2.0 * math.pi * u
        breath = 0.5 * (1.0 - math.cos(ph))
        sway = math.sin(ph)
        idle_times.append(round(u * idle_dur, 5))
        idle_pos.append([
            hip_t[0] + 0.0009 * idle_scale * sway,
            hip_t[1] + 0.0018 * idle_scale * breath,
            hip_t[2] - 0.0005 * idle_scale * breath,
        ])
        idle_rot.append(deg_to_quat(
            0.14 * idle_scale * sway,
            0.32 * idle_scale * breath,
            0.35 * idle_scale * sway,
        ))
    idle_pos[-1] = list(hip_t)
    idle_rot[-1] = list(idle_r)
    clip_idle = make_clip("idle", [
        {"node": 1, "path": "translation", "times": idle_times, "values": idle_pos},
        {"node": 1, "path": "rotation",    "times": idle_times, "values": idle_rot},
    ])

    # 2. ADS steady stance (1.0s)
    clip_ads = make_clip("ads", [
        {"node": 1, "path": "translation", "times": [0.0, 1.0], "values": [ads_t, ads_t]},
        {"node": 1, "path": "rotation",    "times": [0.0, 1.0], "values": [ads_r, ads_r]},
    ])

    # 3. Fire additive blowback (delta relative to t=0)
    fd = spec["fire_dur"]
    kb = spec["kick_back"]
    kp = spec["kick_pitch"]
    if wname == "grenade":
        # C++ drives continuous cook wind-up (GST_INHAND) -> throw lunge (GST_THROWING); keep clip_fire neutral.
        clip_fire = make_clip("fire", [
            {"node": 1, "path": "translation", "times": [0.0, fd], "values": [[0.0, 0.0, 0.0], [0.0, 0.0, 0.0]]},
            {"node": 1, "path": "rotation",    "times": [0.0, fd], "values": [idle_r, idle_r]},
        ])
    elif wname == "knife":
        slash_beats = [
            (0.00, (0.000,  0.000,  0.000), ( 0.0,   0.0,   0.0)),
            (0.22, (-0.022, -0.010, -0.018), (18.0, -12.0, -24.0)),
            (0.48, (-0.014, -0.014, -0.006), (11.0,  -7.0, -14.0)),
            (1.00, (0.000,  0.000,  0.000), ( 0.0,   0.0,   0.0)),
        ]
        ft, fp, fr = sample_beat_curve(fd, slash_beats, [0.0, 0.0, 0.0], n_grid=17)
        clip_fire = make_clip("fire", [
            {"node": 1, "path": "translation", "times": ft, "values": fp},
            {"node": 1, "path": "rotation",    "times": ft, "values": fr},
        ])
    else:
        u_peak = 0.14
        u_grid = {round(i / 16.0, 6) for i in range(17)} | {u_peak, 0.56}
        u_list = sorted(u_grid)
        fire_times, fire_wpn_t, fire_wpn_r, fire_bolt_t = [], [], [], []
        for u in u_list:
            if u <= u_peak:
                imp = math.sin((u / u_peak) * math.pi * 0.5)
                settle = 0.0
            else:
                v = (u - u_peak) / (1.0 - u_peak)
                imp = 1.0 - smootherstep01(v)
                settle = -0.08 * math.sin(v * math.pi) * (1.0 - v)
            fire_times.append(round(u * fd, 5))
            fire_wpn_t.append([0.0, kb * 0.08 * imp, kb * imp])
            fire_wpn_r.append(deg_to_quat(0.0, kp * (imp + settle), -1.3 * imp))
            if bolt_base is not None:
                if u <= 0.15:
                    b_imp = math.sin((u / 0.15) * math.pi * 0.5)
                elif u <= 0.56:
                    b_imp = 1.0 - smootherstep01((u - 0.15) / 0.41)
                else:
                    b_imp = 0.0
                fire_bolt_t.append(bolt_off(0.0, 0.0, 0.028 * b_imp))
        fire_wpn_t[0] = [0.0, 0.0, 0.0]
        fire_wpn_t[-1] = [0.0, 0.0, 0.0]
        fire_wpn_r[0] = list(idle_r)
        fire_wpn_r[-1] = list(idle_r)
        fire_ch = [
            {"node": 1, "path": "translation", "times": fire_times, "values": fire_wpn_t},
            {"node": 1, "path": "rotation",    "times": fire_times, "values": fire_wpn_r},
        ]
        if bolt_base is not None:
            fire_bolt_t[0] = bolt_off(0.0, 0.0, 0.0)
            fire_bolt_t[-1] = bolt_off(0.0, 0.0, 0.0)
            fire_ch.append({"node": 2, "path": "translation", "times": fire_times, "values": fire_bolt_t})
        clip_fire = make_clip("fire", fire_ch)

    # 4. Reload (1.0s normalized, per-weapon-class beats synced to C++ hand_l choreography)
    if wname == "shotgun":
        rel_beats = [
            (0.00, ( 0.000,  0.000,  0.000), ( 0.0,  0.0,   0.0)),
            (0.15, (-0.014, -0.022, -0.014), (15.0,  4.0, -26.0)),
            (0.26, (-0.013, -0.015, -0.014), (15.0,  7.0, -25.0)),
            (0.35, (-0.014, -0.022, -0.014), (15.0,  4.0, -26.0)),
            (0.44, (-0.013, -0.015, -0.014), (15.0,  7.0, -25.0)),
            (0.53, (-0.014, -0.022, -0.014), (15.0,  4.0, -26.0)),
            (0.62, (-0.013, -0.015, -0.014), (15.0,  7.0, -25.0)),
            (0.73, (-0.010, -0.014, -0.010), (10.0, -4.0, -14.0)),
            (0.83, (-0.008, -0.016,  0.002), ( 8.0, -7.0,  -6.0)),
            (0.91, (-0.003,  0.003, -0.008), ( 3.0,  2.0,   3.0)),
            (1.00, ( 0.000,  0.000,  0.000), ( 0.0,  0.0,   0.0)),
        ]
    elif wname == "sniper":
        rel_beats = [
            (0.00, ( 0.000,  0.000,  0.000), ( 0.0,   0.0,   0.0)),
            (0.14, (-0.014, -0.024, -0.018), (18.0, -12.0, -22.0)),
            (0.22, (-0.015, -0.028, -0.017), (18.0, -15.0, -23.0)),
            (0.32, (-0.013, -0.020, -0.016), (16.0, -10.0, -19.0)),
            (0.42, (-0.011, -0.008, -0.014), (15.0,  -4.0, -14.0)),
            (0.52, (-0.008, -0.012, -0.010), (10.0,  -6.0, -12.0)),
            (0.90, (-0.005, -0.006, -0.006), ( 5.0,  -2.0,  -6.0)),
            (1.00, ( 0.000,  0.000,  0.000), ( 0.0,   0.0,   0.0)),
        ]
    elif wname in ("pistol", "akimbo"):
        rel_beats = [
            (0.00, ( 0.000,  0.000,  0.000), ( 0.0,  0.0,   0.0)),
            (0.14, (-0.012, -0.018, -0.014), (16.0,  7.0, -20.0)),
            (0.24, (-0.013, -0.022, -0.013), (16.0,  9.0, -22.0)),
            (0.38, (-0.012, -0.018, -0.014), (15.0,  6.0, -19.0)),
            (0.54, (-0.010, -0.006, -0.012), (14.0, 11.0, -14.0)),
            (0.66, (-0.009, -0.012, -0.010), (12.0,  2.0, -12.0)),
            (0.78, (-0.008, -0.014, -0.002), (10.0, -3.0,  -6.0)),
            (0.88, (-0.003,  0.003, -0.008), ( 3.0,  2.0,   3.0)),
            (1.00, ( 0.000,  0.000,  0.000), ( 0.0,  0.0,   0.0)),
        ]
    elif wname in ("knife", "grenade"):
        rel_beats = [
            (0.00, ( 0.000,  0.000,  0.000), (0.0,  0.0,   0.0)),
            (0.45, (-0.006, -0.010, -0.006), (8.0, -6.0, -10.0)),
            (1.00, ( 0.000,  0.000,  0.000), (0.0,  0.0,   0.0)),
        ]
    else:
        # assault, carbine, subgun
        rel_beats = [
            (0.00, ( 0.000,  0.000,  0.000), ( 0.0,   0.0,   0.0)),
            (0.15, (-0.014, -0.024, -0.018), (18.0, -14.0, -22.0)),
            (0.23, (-0.015, -0.028, -0.017), (18.0, -16.0, -23.0)),
            (0.38, (-0.012, -0.018, -0.016), (16.0,  -8.0, -18.0)),
            (0.55, (-0.011, -0.008, -0.014), (15.0,  -3.5, -14.0)),
            (0.66, (-0.011, -0.017, -0.012), (14.0, -10.0, -14.0)),
            (0.78, (-0.010, -0.019, -0.003), (12.0, -13.0,  -8.0)),
            (0.86, (-0.004,  0.004, -0.012), ( 4.0,   3.0,   4.0)),
            (1.00, ( 0.000,  0.000,  0.000), ( 0.0,   0.0,   0.0)),
        ]
    rel_times, rel_pos, rel_rot = sample_beat_curve(1.0, rel_beats, hip_t, n_grid=25)
    rel_pos[0] = list(hip_t)
    rel_pos[-1] = list(hip_t)
    rel_rot[0] = list(idle_r)
    rel_rot[-1] = list(idle_r)
    rel_ch = [
        {"node": 1, "path": "translation", "times": rel_times, "values": rel_pos},
        {"node": 1, "path": "rotation",    "times": rel_times, "values": rel_rot},
    ]
    if bolt_base is not None:
        # Bolt-action overrides node 2 in C++ during [0.50..0.94]; semi-auto carbine uses this 0.78 rack peak.
        rel_bolt = []
        for t in rel_times:
            if t <= 0.70 or t >= 0.87:
                dz = 0.0
            elif t <= 0.78:
                dz = 0.032 * smootherstep01((t - 0.70) / 0.08)
            else:
                dz = 0.032 * (1.0 - smootherstep01((t - 0.78) / 0.09))
            rel_bolt.append(bolt_off(0.0, 0.0, dz))
        rel_ch.append({"node": 2, "path": "translation", "times": rel_times, "values": rel_bolt})
    clip_reload = make_clip("reload", rel_ch)

    # 5. Sprint tactical carry stance (steady per-weapon-class carry; C++ drives velocity-matched stride bob)
    sprint_table = {
        "knife":   ((-0.010, -0.020, -0.014), (14.0, -16.0, -14.0)),
        "pistol":  ((-0.010, -0.022, -0.018), (14.0, -14.0, -10.0)),
        "carbine": ((-0.014, -0.025, -0.018), (23.0, -14.0, -14.0)),
        "shotgun": ((-0.014, -0.025, -0.016), (23.0, -14.0, -15.0)),
        "subgun":  ((-0.012, -0.022, -0.016), (20.0, -13.0, -12.0)),
        "sniper":  ((-0.015, -0.026, -0.014), (25.0, -13.0, -15.0)),
        "assault": ((-0.014, -0.026, -0.020), (24.0, -14.0, -14.0)),
        "grenade": ((-0.010, -0.022, -0.012), (12.0, -12.0,  -9.0)),
        "akimbo":  ((-0.008, -0.022, -0.016), (10.0, -15.0,  -9.0)),
    }
    spr_off, spr_ang = sprint_table[wname]
    spr_pos = [hip_t[0] + spr_off[0], hip_t[1] + spr_off[1], hip_t[2] + spr_off[2]]
    spr_rot = deg_to_quat(spr_ang[0], spr_ang[1], spr_ang[2])
    clip_sprint = make_clip("sprint", [
        {"node": 1, "path": "translation", "times": [0.0, 1.0], "values": [spr_pos, spr_pos]},
        {"node": 1, "path": "rotation",    "times": [0.0, 1.0], "values": [spr_rot, spr_rot]},
    ])

    # 6. Draw raise (0.45s, also played in reverse 1->0 for holster by C++)
    if wname in ("sniper", "shotgun", "assault"):
        draw_beats = [
            (0.00, (-0.024, -0.082, -0.028), (12.0, -30.0, -20.0)),
            (0.45, (-0.008, -0.022, -0.010), ( 4.0,  -8.0,  -6.0)),
            (0.76, ( 0.000,  0.0035, 0.000), ( 0.0,   1.5,   1.2)),
            (1.00, ( 0.000,  0.000,  0.000), ( 0.0,   0.0,   0.0)),
        ]
    elif wname in ("carbine", "subgun"):
        draw_beats = [
            (0.00, (-0.020, -0.072, -0.025), (10.0, -26.0, -17.0)),
            (0.44, (-0.006, -0.018, -0.008), ( 3.0,  -6.5,  -5.0)),
            (0.76, ( 0.000,  0.0030, 0.000), ( 0.0,   1.4,   1.0)),
            (1.00, ( 0.000,  0.000,  0.000), ( 0.0,   0.0,   0.0)),
        ]
    else:
        # knife, pistol, grenade, akimbo
        draw_beats = [
            (0.00, (-0.016, -0.064, -0.022), ( 9.0, -24.0, -14.0)),
            (0.42, (-0.005, -0.015, -0.007), ( 2.5,  -5.5,  -4.0)),
            (0.75, ( 0.000,  0.0025, 0.000), ( 0.0,   1.2,   0.8)),
            (1.00, ( 0.000,  0.000,  0.000), ( 0.0,   0.0,   0.0)),
        ]
    draw_times, draw_pos, draw_rot = sample_beat_curve(0.45, draw_beats, hip_t, n_grid=17)
    draw_pos[-1] = list(hip_t)
    draw_rot[-1] = list(idle_r)
    clip_draw = make_clip("draw", [
        {"node": 1, "path": "translation", "times": draw_times, "values": draw_pos},
        {"node": 1, "path": "rotation",    "times": draw_times, "values": draw_rot},
    ])

    # 7. Inspect showcase (2.65s, smooth eased presentation per weapon class)
    if wname == "knife":
        insp_beats = [
            (0.00, ( 0.000, 0.000,  0.000), (  0.0,  0.0,   0.0)),
            (0.18, (-0.016, 0.014, -0.012), ( 22.0,  8.0, -28.0)),
            (0.42, (-0.014, 0.017, -0.014), ( 18.0, 11.0, -34.0)),
            (0.68, ( 0.008, 0.012, -0.010), (-20.0, -4.0,  30.0)),
            (0.84, ( 0.004, 0.006, -0.004), (-10.0, -2.0,  14.0)),
            (1.00, ( 0.000, 0.000,  0.000), (  0.0,  0.0,   0.0)),
        ]
    elif wname == "grenade":
        insp_beats = [
            (0.00, ( 0.000, 0.000,  0.000), (  0.0,  0.0,   0.0)),
            (0.18, (-0.014, 0.014, -0.010), ( 18.0,  6.0, -24.0)),
            (0.42, (-0.012, 0.016, -0.012), ( 14.0,  9.0, -28.0)),
            (0.68, ( 0.006, 0.012, -0.008), (-16.0,  2.0,  24.0)),
            (0.84, ( 0.003, 0.006, -0.004), ( -8.0,  1.0,  12.0)),
            (1.00, ( 0.000, 0.000,  0.000), (  0.0,  0.0,   0.0)),
        ]
    elif wname in ("pistol", "akimbo"):
        insp_beats = [
            (0.00, ( 0.000, 0.000,  0.000), (  0.0,  0.0,   0.0)),
            (0.17, (-0.018, 0.015, -0.012), ( 26.0,  8.0, -30.0)),
            (0.43, (-0.015, 0.018, -0.014), ( 22.0, 12.0, -36.0)),
            (0.70, ( 0.008, 0.013, -0.010), (-22.0, -5.0,  32.0)),
            (0.86, ( 0.004, 0.005, -0.004), (-10.0, -2.0,  14.0)),
            (1.00, ( 0.000, 0.000,  0.000), (  0.0,  0.0,   0.0)),
        ]
    else:
        insp_beats = [
            (0.00, ( 0.000, 0.000,  0.000), (  0.0,  0.0,   0.0)),
            (0.17, (-0.022, 0.016, -0.014), ( 30.0, 10.0, -34.0)),
            (0.43, (-0.018, 0.020, -0.016), ( 24.0, 14.0, -40.0)),
            (0.70, ( 0.008, 0.014, -0.012), (-24.0, -6.0,  36.0)),
            (0.86, ( 0.004, 0.006, -0.004), (-10.0, -2.0,  15.0)),
            (1.00, ( 0.000, 0.000,  0.000), (  0.0,  0.0,   0.0)),
        ]
    insp_times, insp_pos, insp_rot = sample_beat_curve(2.65, insp_beats, hip_t, n_grid=25)
    insp_pos[0] = list(hip_t)
    insp_pos[-1] = list(hip_t)
    insp_rot[0] = list(idle_r)
    insp_rot[-1] = list(idle_r)
    clip_inspect = make_clip("inspect", [
        {"node": 1, "path": "translation", "times": insp_times, "values": insp_pos},
        {"node": 1, "path": "rotation",    "times": insp_times, "values": insp_rot},
    ])

    return [clip_idle, clip_ads, clip_fire, clip_reload, clip_sprint, clip_draw, clip_inspect]


# ---------------------------------------------------------------------------
# glTF 2.0 Binary (.glb) writer
# ---------------------------------------------------------------------------

def make_inv_bind_t(t):
    return [
        1.0, 0.0, 0.0, 0.0,
        0.0, 1.0, 0.0, 0.0,
        0.0, 0.0, 1.0, 0.0,
        -t[0], -t[1], -t[2], 1.0,
    ]


def write_glb(out_path: str, meshes: list, muzzle, spec: dict, weapon_jpg_bytes: bytes, hands_jpg_bytes: bytes):
    """Assemble and serialize a complete binary glTF 2.0 (.glb) file."""
    bin_buf = bytearray()
    buffer_views = []
    accessors = []

    def add_bv(data: bytes, target: int = 0) -> int:
        while len(bin_buf) % 4 != 0:
            bin_buf.append(0)
        offset = len(bin_buf)
        bin_buf.extend(data)
        bv = {"buffer": 0, "byteOffset": offset, "byteLength": len(data)}
        if target:
            bv["target"] = target
        buffer_views.append(bv)
        return len(buffer_views) - 1

    def add_acc(bv: int, comp_type: int, count: int, acc_type: str, vmin=None, vmax=None) -> int:
        acc = {"bufferView": bv, "componentType": comp_type, "count": count, "type": acc_type}
        if vmin is not None:
            acc["min"] = vmin
        if vmax is not None:
            acc["max"] = vmax
        accessors.append(acc)
        return len(accessors) - 1

    # Images: 0=weapon albedo, 1=weapon MR, 2=weapon normal, 3=hands albedo
    mr_png, norm_png = build_procedural_pbr_pngs(
        spec["metallic"], spec["roughness"], is_blade=(spec["name"] == "knife")
    )
    bv_wpn_alb = add_bv(weapon_jpg_bytes)
    bv_wpn_mr = add_bv(mr_png)
    bv_wpn_nm = add_bv(norm_png)
    bv_hnd_alb = add_bv(hands_jpg_bytes)

    images = [
        {"bufferView": bv_wpn_alb, "mimeType": "image/jpeg"},
        {"bufferView": bv_wpn_mr,  "mimeType": "image/png"},
        {"bufferView": bv_wpn_nm,  "mimeType": "image/png"},
        {"bufferView": bv_hnd_alb, "mimeType": "image/jpeg"},
    ]
    samplers = [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}]
    textures = [
        {"sampler": 0, "source": 0},
        {"sampler": 0, "source": 1},
        {"sampler": 0, "source": 2},
        {"sampler": 0, "source": 3},
    ]
    materials = [
        {
            "name": "weapon",
            "doubleSided": True,
            "pbrMetallicRoughness": {
                "baseColorTexture": {"index": 0},
                "baseColorFactor": [1.0, 1.0, 1.0, 1.0],
                "metallicRoughnessTexture": {"index": 1},
                "metallicFactor": 1.0,
                "roughnessFactor": 1.0,
            },
            "normalTexture": {"index": 2, "scale": 0.75},
        },
        {
            "name": "hands",
            "doubleSided": True,
            "pbrMetallicRoughness": {
                "baseColorTexture": {"index": 3},
                "baseColorFactor": [1.0, 1.0, 1.0, 1.0],
                "metallicFactor": 0.02,
                "roughnessFactor": 0.85,
            },
        },
    ]

    # Mesh primitives
    gltf_primitives = []
    for m in meshes:
        if not m["positions"] or not m["indices"]:
            continue
        is_hands = m.get("is_hands", "hand" in m["name"])
        mat_idx = 1 if is_hands else 0
        joint_id = m.get("joint_id", 4 if is_hands else 0)

        pos_bytes = bytearray()
        nrm_bytes = bytearray()
        uv_bytes = bytearray()
        jnt_bytes = bytearray()
        wgt_bytes = bytearray()
        idx_bytes = bytearray()

        pmin = [1e9, 1e9, 1e9]
        pmax = [-1e9, -1e9, -1e9]
        for (px, py, pz), (nx, ny, nz), (u, v) in zip(m["positions"], m["normals"], m["uvs"]):
            pmin = [min(pmin[0], px), min(pmin[1], py), min(pmin[2], pz)]
            pmax = [max(pmax[0], px), max(pmax[1], py), max(pmax[2], pz)]
            pos_bytes.extend(struct.pack("<3f", px, py, pz))
            nrm_bytes.extend(struct.pack("<3f", nx, ny, nz))
            uv_bytes.extend(struct.pack("<2f", u, v))
            jnt_bytes.extend(struct.pack("<4B", joint_id, 0, 0, 0))
            wgt_bytes.extend(struct.pack("<4f", 1.0, 0.0, 0.0, 0.0))

        for idx in m["indices"]:
            idx_bytes.extend(struct.pack("<I", idx))

        nverts = len(m["positions"])
        ninds = len(m["indices"])

        acc_pos = add_acc(add_bv(bytes(pos_bytes), 34962), 5126, nverts, "VEC3", pmin, pmax)
        acc_nrm = add_acc(add_bv(bytes(nrm_bytes), 34962), 5126, nverts, "VEC3")
        acc_uv  = add_acc(add_bv(bytes(uv_bytes),  34962), 5126, nverts, "VEC2")
        acc_jnt = add_acc(add_bv(bytes(jnt_bytes), 34962), 5121, nverts, "VEC4")
        acc_wgt = add_acc(add_bv(bytes(wgt_bytes), 34962), 5126, nverts, "VEC4")
        acc_idx = add_acc(add_bv(bytes(idx_bytes), 34963), 5125, ninds,  "SCALAR")

        gltf_primitives.append({
            "attributes": {
                "POSITION": acc_pos,
                "NORMAL": acc_nrm,
                "TEXCOORD_0": acc_uv,
                "JOINTS_0": acc_jnt,
                "WEIGHTS_0": acc_wgt,
            },
            "indices": acc_idx,
            "material": mat_idx,
        })

    # Skinning inverse bind matrices: 6 joints -> [weapon, bolt, hands, tag_muzzle, hand_r, hand_l]
    bolt_t = list(spec.get("bolt_pivot", [0.0, 0.0, 0.0]))
    muzzle_t = list(muzzle) if muzzle else [0.06, -0.05, -0.24]
    hand_r_t = list(spec["hand_r_pivot"])
    hand_l_t = list(spec["hand_l_pivot"])

    ibm_floats = (
        make_inv_bind_t([0.0, 0.0, 0.0]) +
        make_inv_bind_t(bolt_t) +
        make_inv_bind_t([0.0, 0.0, 0.0]) +
        make_inv_bind_t(muzzle_t) +
        make_inv_bind_t(hand_r_t) +
        make_inv_bind_t(hand_l_t)
    )
    ibm_bytes = struct.pack("<96f", *ibm_floats)
    acc_ibm = add_acc(add_bv(ibm_bytes), 5126, 6, "MAT4")

    # Nodes:
    # 0=root, 1=weapon, 2=bolt, 3=hands, 4=tag_muzzle, 5=hand_r, 6=hand_l, 7=mesh_root, [8=bolt_knob]
    bolt_node = {"name": "bolt", "translation": bolt_t, "rotation": [0.0, 0.0, 0.0, 1.0]}
    nodes = [
        {"name": "root", "children": [1, 7]},
        {"name": "weapon", "children": [2, 3, 4], "translation": [0.0, 0.0, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0]},
        bolt_node,
        {"name": "hands", "children": [5, 6], "translation": [0.0, 0.0, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0]},
        {"name": "tag_muzzle", "translation": muzzle_t},
        {"name": "hand_r", "translation": hand_r_t, "rotation": [0.0, 0.0, 0.0, 1.0]},
        {"name": "hand_l", "translation": hand_l_t, "rotation": [0.0, 0.0, 0.0, 1.0]},
        {"name": "mesh_root", "mesh": 0, "skin": 0},
    ]
    if "bolt_knob_offset" in spec:
        bolt_node["children"] = [8]
        nodes.append({"name": "bolt_knob", "translation": list(spec["bolt_knob_offset"])})

    # Animations
    gltf_anims = []
    for clip in build_clips(spec):
        samplers_a = []
        channels_a = []
        for ch in clip["channels"]:
            times = ch["times"]
            vals = ch["values"]
            t_bytes = struct.pack(f"<{len(times)}f", *times)
            acc_t = add_acc(add_bv(t_bytes), 5126, len(times), "SCALAR", [min(times)], [max(times)])

            vtype = "VEC4" if ch["path"] == "rotation" else "VEC3"
            flat_v = [x for row in vals for x in row]
            v_bytes = struct.pack(f"<{len(flat_v)}f", *flat_v)
            acc_v = add_acc(add_bv(v_bytes), 5126, len(vals), vtype)

            s_idx = len(samplers_a)
            samplers_a.append({"input": acc_t, "interpolation": "LINEAR", "output": acc_v})
            channels_a.append({"sampler": s_idx, "target": {"node": ch["node"], "path": ch["path"]}})

        gltf_anims.append({"name": clip["name"], "samplers": samplers_a, "channels": channels_a})

    while len(bin_buf) % 4 != 0:
        bin_buf.append(0)

    gltf_json = {
        "asset": {"version": "2.0", "generator": "AssaultCubeModern MD3->glTF Pipeline"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": nodes,
        "meshes": [{"name": spec["name"], "primitives": gltf_primitives}],
        "skins": [{"inverseBindMatrices": acc_ibm, "joints": [1, 2, 3, 4, 5, 6], "skeleton": 1}],
        "materials": materials,
        "textures": textures,
        "images": images,
        "samplers": samplers,
        "animations": gltf_anims,
        "buffers": [{"byteLength": len(bin_buf)}],
        "bufferViews": buffer_views,
        "accessors": accessors,
    }

    json_bytes = json.dumps(gltf_json, separators=(",", ":")).encode("utf-8")
    while len(json_bytes) % 4 != 0:
        json_bytes += b" "

    total_len = 12 + 8 + len(json_bytes) + 8 + len(bin_buf)
    header = struct.pack("<3I", 0x46546C67, 2, total_len)
    json_hdr = struct.pack("<2I", len(json_bytes), 0x4E4F534A)
    bin_hdr = struct.pack("<2I", len(bin_buf), 0x004E4942)

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as out:
        out.write(header)
        out.write(json_hdr)
        out.write(json_bytes)
        out.write(bin_hdr)
        out.write(bin_buf)

    return total_len, sum(len(m["indices"]) // 3 for m in meshes)


# ---------------------------------------------------------------------------
# Per-weapon hand & rig configurations (verified against MD3 grip/forend coordinates)
# ---------------------------------------------------------------------------

WEAPON_SPECS = [
    {
        "name": "knife", "src_dir": "knife",
        "hip": (0.02, 0.10, -0.04), "ads_pos": (-0.16, 0.12, 0.06), "ads_ang": (8.0, 2.0, 0.0),
        "metallic": 0.72, "roughness": 0.30, "fire_dur": 0.22, "kick_back": 0.025, "kick_pitch": -8.0,
        "keep_md3_hand_r": True,
        "hand_r_pivot": [0.0623, -0.1008, -0.1587],
        "hand_l_pivot": [-0.0720, -0.1180, -0.1950],
        "hand_l_cfg": {
            "side": -1,
            "palm_center": (-0.0720, -0.1180, -0.1950),
            "fwd_dir": (0.55, 0.30, -0.78),
            "dorsal_dir": (-0.75, 0.40, -0.52),
            "elbow_pos": (-0.1550, -0.2150, 0.0550),
            "wrist_offset": 0.030,
            "palm_width": 0.0225,
            "palm_thick": 0.0105,
            "palm_cup": 0.0040,
            "palm_arch_deg": 14.0,
            "fingers": [
                (4.0, 28.0, 36.0, 22.0),
                (1.0, 34.0, 42.0, 26.0),
                (-2.0, 40.0, 48.0, 30.0),
                (-5.0, 46.0, 52.0, 34.0),
            ],
            "thumb": (26.0, 18.0, 22.0),
        },
    },
    {
        "name": "pistol", "src_dir": "pistol",
        "hip": (0.02, 0.10, -0.05), "ads_pos": (-0.427, 0.08, 0.30), "ads_ang": (0.0, 0.0, 0.0),
        "metallic": 0.60, "roughness": 0.38, "fire_dur": 0.16, "kick_back": 0.018, "kick_pitch": 6.5,
        "keep_md3_hand_r": True,
        "hand_r_pivot": [0.0614, -0.0967, -0.1667],
        "hand_l_pivot": [0.0410, -0.1060, -0.1650],
        "hand_l_cfg": {
            "side": -1,
            "palm_center": (0.0410, -0.1060, -0.1650),
            "fwd_dir": (0.45, -0.14, -0.88),
            "dorsal_dir": (-0.86, -0.28, -0.42),
            "elbow_pos": (-0.0750, -0.2100, 0.0650),
            "wrist_offset": 0.030,
            "palm_width": 0.0225,
            "palm_thick": 0.0100,
            "palm_cup": 0.0040,
            "palm_arch_deg": 20.0,
            # Support fingers wrap snugly around front of right grip; thumb rides forward along left frame
            "fingers": [
                (2.0, 56.0, 66.0, 46.0),
                (0.0, 58.0, 68.0, 48.0),
                (-2.0, 60.0, 70.0, 48.0),
                (-4.0, 62.0, 70.0, 50.0),
            ],
            "thumb": (14.0, 16.0, 10.0),
        },
    },
    {
        "name": "carbine", "src_dir": "carbine",
        "hip": (0.02, 0.10, -0.05), "ads_pos": (-0.27, 0.20, 0.15), "ads_ang": (1.8, 0.3, 0.0),
        "metallic": 0.48, "roughness": 0.44, "fire_dur": 0.22, "kick_back": 0.026, "kick_pitch": 7.5,
        "keep_md3_hand_r": False,
        "bolt_pivot": [0.0643, -0.0780, -0.1450],
        "bolt_knob_offset": [0.0290, -0.0055, 0.0180],
        "bolt_z_shift": 0.010,
        "hand_r_pivot": [0.0780, -0.0940, -0.0840],
        "hand_l_pivot": [0.0550, -0.1230, -0.2650],
        "hand_r_cfg": {
            "side": 1,
            "palm_center": (0.0780, -0.0940, -0.0840),
            "fwd_dir": (-0.10, -0.36, -0.92),
            "dorsal_dir": (0.92, 0.28, -0.26),
            "elbow_pos": (0.1450, -0.2000, 0.0800),
            "wrist_offset": 0.030,
            "palm_width": 0.0220,
            "palm_thick": 0.0105,
            "palm_cup": 0.0042,
            "palm_arch_deg": 18.0,
            # Index reaches forward along trigger guard; middle/ring/pinky wrap snugly around stock wrist
            "fingers": [
                (6.0, 18.0, 28.0, 20.0),
                (0.0, 62.0, 76.0, 56.0),
                (-2.0, 66.0, 78.0, 58.0),
                (-5.0, 68.0, 80.0, 60.0),
            ],
            "thumb": (24.0, 18.0, 32.0),
        },
        "hand_l_cfg": {
            "side": -1,
            "palm_center": (0.0550, -0.1230, -0.2650),
            "fwd_dir": (0.62, 0.42, -0.66),
            "dorsal_dir": (-0.68, -0.72, -0.12),
            "elbow_pos": (-0.0780, -0.2150, 0.0600),
            "wrist_offset": 0.030,
            "palm_width": 0.0225,
            "palm_thick": 0.0105,
            "palm_cup": 0.0042,
            "palm_arch_deg": 20.0,
            "fingers": [
                (2.0, 52.0, 64.0, 44.0),
                (0.0, 56.0, 66.0, 46.0),
                (-2.0, 58.0, 68.0, 48.0),
                (-4.0, 60.0, 68.0, 48.0),
            ],
            "thumb": (20.0, 14.0, 16.0),
        },
    },
    {
        "name": "shotgun", "src_dir": "shotgun",
        "hip": (0.02, 0.10, -0.05), "ads_pos": (-0.25, 0.24, 0.14), "ads_ang": (1.8, 0.3, 0.0),
        "metallic": 0.52, "roughness": 0.42, "fire_dur": 0.28, "kick_back": 0.036, "kick_pitch": 10.0,
        "keep_md3_hand_r": False,
        "hand_r_pivot": [0.0720, -0.1100, -0.1380],
        "hand_l_pivot": [0.0510, -0.1250, -0.3450],
        "hand_r_cfg": {
            "side": 1,
            "palm_center": (0.0720, -0.1100, -0.1380),
            "fwd_dir": (-0.14, -0.30, -0.94),
            "dorsal_dir": (0.92, 0.24, -0.30),
            "elbow_pos": (0.1380, -0.2050, 0.0650),
            "wrist_offset": 0.030,
            "palm_width": 0.0220,
            "palm_thick": 0.0105,
            "palm_cup": 0.0042,
            "palm_arch_deg": 18.0,
            "fingers": [
                (6.0, 20.0, 30.0, 22.0),
                (0.0, 62.0, 76.0, 56.0),
                (-2.0, 66.0, 78.0, 58.0),
                (-5.0, 68.0, 80.0, 60.0),
            ],
            "thumb": (24.0, 18.0, 30.0),
        },
        "hand_l_cfg": {
            "side": -1,
            "palm_center": (0.0510, -0.1250, -0.3450),
            "fwd_dir": (0.62, 0.44, -0.64),
            "dorsal_dir": (-0.68, -0.72, -0.12),
            "elbow_pos": (-0.0800, -0.2150, 0.0550),
            "wrist_offset": 0.030,
            "palm_width": 0.0225,
            "palm_thick": 0.0105,
            "palm_cup": 0.0045,
            "palm_arch_deg": 20.0,
            "fingers": [
                (2.0, 54.0, 66.0, 46.0),
                (0.0, 56.0, 68.0, 48.0),
                (-2.0, 58.0, 70.0, 48.0),
                (-4.0, 60.0, 70.0, 50.0),
            ],
            "thumb": (20.0, 14.0, 18.0),
        },
    },
    {
        "name": "subgun", "src_dir": "subgun",
        "hip": (0.06, -0.14, -0.09), "ads_pos": (-0.399, 0.04, 0.24), "ads_ang": (0.0, 0.0, 0.0),
        "metallic": 0.54, "roughness": 0.40, "fire_dur": 0.13, "kick_back": 0.015, "kick_pitch": 4.2,
        "keep_md3_hand_r": False,
        "hand_r_pivot": [0.0740, -0.1150, -0.0920],
        "hand_l_pivot": [0.0440, -0.0950, -0.2380],
        "hand_r_cfg": {
            "side": 1,
            "palm_center": (0.0740, -0.1150, -0.0920),
            "fwd_dir": (-0.18, -0.16, -0.97),
            "dorsal_dir": (0.90, 0.22, -0.37),
            "elbow_pos": (0.1350, -0.2050, 0.0700),
            "wrist_offset": 0.030,
            "palm_width": 0.0220,
            "palm_thick": 0.0105,
            "palm_cup": 0.0042,
            "palm_arch_deg": 20.0,
            "fingers": [
                (6.0, 20.0, 32.0, 24.0),
                (0.0, 64.0, 78.0, 58.0),
                (-2.0, 68.0, 80.0, 60.0),
                (-5.0, 70.0, 82.0, 60.0),
            ],
            "thumb": (22.0, 20.0, 28.0),
        },
        "hand_l_cfg": {
            "side": -1,
            "palm_center": (0.0440, -0.0950, -0.2380),
            "fwd_dir": (0.62, 0.42, -0.66),
            "dorsal_dir": (-0.68, -0.72, -0.12),
            "elbow_pos": (-0.0750, -0.1950, 0.0600),
            "wrist_offset": 0.030,
            "palm_width": 0.0220,
            "palm_thick": 0.0105,
            "palm_cup": 0.0042,
            "palm_arch_deg": 20.0,
            "fingers": [
                (2.0, 54.0, 66.0, 46.0),
                (0.0, 56.0, 68.0, 48.0),
                (-2.0, 58.0, 70.0, 48.0),
                (-4.0, 60.0, 70.0, 50.0),
            ],
            "thumb": (20.0, 14.0, 18.0),
        },
    },
    {
        "name": "sniper", "src_dir": "sniper",
        "hip": (0.02, 0.10, -0.05), "ads_pos": (-0.445, 0.20, 0.18), "ads_ang": (0.0, 0.0, 0.0),
        "metallic": 0.56, "roughness": 0.38, "fire_dur": 0.30, "kick_back": 0.038, "kick_pitch": 10.5,
        "keep_md3_hand_r": False,
        "bolt_pivot": [0.0643, -0.0780, -0.1550],
        "bolt_knob_offset": [0.0290, -0.0055, 0.0180],
        "bolt_z_shift": 0.0,
        "hand_r_pivot": [0.0780, -0.0940, -0.0950],
        "hand_l_pivot": [0.0550, -0.1230, -0.2760],
        "hand_r_cfg": {
            "side": 1,
            "palm_center": (0.0780, -0.0940, -0.0950),
            "fwd_dir": (-0.10, -0.36, -0.92),
            "dorsal_dir": (0.92, 0.28, -0.26),
            "elbow_pos": (0.1450, -0.2000, 0.0700),
            "wrist_offset": 0.030,
            "palm_width": 0.0220,
            "palm_thick": 0.0105,
            "palm_cup": 0.0042,
            "palm_arch_deg": 18.0,
            "fingers": [
                (6.0, 18.0, 28.0, 20.0),
                (0.0, 62.0, 76.0, 56.0),
                (-2.0, 66.0, 78.0, 58.0),
                (-5.0, 68.0, 80.0, 60.0),
            ],
            "thumb": (24.0, 18.0, 32.0),
        },
        "hand_l_cfg": {
            "side": -1,
            "palm_center": (0.0550, -0.1230, -0.2760),
            "fwd_dir": (0.62, 0.42, -0.66),
            "dorsal_dir": (-0.68, -0.72, -0.12),
            "elbow_pos": (-0.0780, -0.2150, 0.0550),
            "wrist_offset": 0.030,
            "palm_width": 0.0225,
            "palm_thick": 0.0105,
            "palm_cup": 0.0042,
            "palm_arch_deg": 20.0,
            "fingers": [
                (2.0, 52.0, 64.0, 44.0),
                (0.0, 56.0, 66.0, 46.0),
                (-2.0, 58.0, 68.0, 48.0),
                (-4.0, 60.0, 68.0, 48.0),
            ],
            "thumb": (20.0, 14.0, 16.0),
        },
    },
    {
        "name": "assault", "src_dir": "assault",
        "hip": (0.02, 0.10, -0.05), "ads_pos": (-0.28, 0.22, 0.15), "ads_ang": (1.8, 0.3, 0.0),
        "metallic": 0.58, "roughness": 0.38, "fire_dur": 0.14, "kick_back": 0.020, "kick_pitch": 5.2,
        "keep_md3_hand_r": False,
        "hand_r_pivot": [0.0720, -0.1140, -0.0740],
        "hand_l_pivot": [0.0540, -0.1110, -0.2850],
        "hand_r_cfg": {
            "side": 1,
            "palm_center": (0.0720, -0.1140, -0.0740),
            "fwd_dir": (-0.18, -0.18, -0.96),
            "dorsal_dir": (0.90, 0.22, -0.37),
            "elbow_pos": (0.1400, -0.2100, 0.0750),
            "wrist_offset": 0.030,
            "palm_width": 0.0220,
            "palm_thick": 0.0105,
            "palm_cup": 0.0042,
            "palm_arch_deg": 20.0,
            "fingers": [
                (6.0, 20.0, 32.0, 24.0),
                (0.0, 64.0, 78.0, 58.0),
                (-2.0, 68.0, 80.0, 60.0),
                (-5.0, 70.0, 82.0, 60.0),
            ],
            "thumb": (22.0, 20.0, 28.0),
        },
        "hand_l_cfg": {
            "side": -1,
            "palm_center": (0.0540, -0.1110, -0.2850),
            "fwd_dir": (0.62, 0.42, -0.66),
            "dorsal_dir": (-0.68, -0.72, -0.12),
            "elbow_pos": (-0.0750, -0.2100, 0.0550),
            "wrist_offset": 0.030,
            "palm_width": 0.0225,
            "palm_thick": 0.0105,
            "palm_cup": 0.0042,
            "palm_arch_deg": 20.0,
            "fingers": [
                (2.0, 52.0, 64.0, 44.0),
                (0.0, 56.0, 66.0, 46.0),
                (-2.0, 58.0, 68.0, 48.0),
                (-4.0, 60.0, 68.0, 48.0),
            ],
            "thumb": (20.0, 14.0, 16.0),
        },
    },
    {
        "name": "grenade", "src_dir": "grenade",
        "hip": (0.02, 0.10, -0.04), "ads_pos": (-0.16, 0.10, 0.10), "ads_ang": (0.0, 2.0, 0.0),
        "metallic": 0.35, "roughness": 0.55, "fire_dur": 0.24, "kick_back": 0.020, "kick_pitch": -6.0,
        "keep_md3_hand_r": True,
        "hand_r_pivot": [0.0593, -0.1000, -0.1650],
        "hand_l_pivot": [-0.0210, -0.0920, -0.1720],
        "hand_l_cfg": {
            "side": -1,
            "palm_center": (-0.0210, -0.0920, -0.1720),
            "fwd_dir": (0.72, 0.28, -0.63),
            "dorsal_dir": (-0.66, 0.44, -0.61),
            "elbow_pos": (-0.1150, -0.2050, 0.0600),
            "wrist_offset": 0.030,
            "palm_width": 0.0220,
            "palm_thick": 0.0100,
            "palm_cup": 0.0040,
            "palm_arch_deg": 14.0,
            # Index & thumb poised near grenade pin/ring; other fingers relaxed-curled
            "fingers": [
                (5.0, 36.0, 46.0, 34.0),
                (1.0, 46.0, 56.0, 38.0),
                (-2.0, 54.0, 62.0, 42.0),
                (-5.0, 60.0, 66.0, 44.0),
            ],
            "thumb": (22.0, 16.0, 28.0),
        },
    },
    {
        "name": "akimbo", "src_dir": "pistol",
        "hip": (0.02, 0.10, -0.05), "ads_pos": (-0.14, 0.08, 0.12), "ads_ang": (2.0, 0.0, 0.0),
        "metallic": 0.64, "roughness": 0.34, "fire_dur": 0.15, "kick_back": 0.017, "kick_pitch": 5.8,
        "keep_md3_hand_r": True,
        "hand_r_pivot": [0.0614, -0.0967, -0.1667],
        "hand_l_pivot": [-0.0410, -0.1060, -0.1650],
        # No hand_l geometry on akimbo so left/right dual-wield mirroring stays clean
    },
]


def assemble_weapon_meshes(md3_meshes: list, spec: dict) -> list:
    """Combine weapon MD3 geometry, rigged bolt (if any), and sculpted hand_r / hand_l primitives."""
    out_meshes = []

    for m in md3_meshes:
        is_hand = ("hand" in m["name"])
        if is_hand:
            if spec.get("keep_md3_hand_r", False):
                out_meshes.append({
                    "name": "hand_r",
                    "joint_id": 4,
                    "is_hands": True,
                    "positions": m["positions"],
                    "normals": m["normals"],
                    "uvs": m["uvs"],
                    "indices": m["indices"],
                })
        else:
            out_meshes.append({
                "name": m["name"],
                "joint_id": 0,
                "is_hands": False,
                "positions": m["positions"],
                "normals": m["normals"],
                "uvs": m["uvs"],
                "indices": m["indices"],
            })

    if "bolt_z_shift" in spec:
        out_meshes.append(build_bolt_mesh(spec["bolt_z_shift"]))

    if not spec.get("keep_md3_hand_r", False) and "hand_r_cfg" in spec:
        out_meshes.append(build_sculpted_hand("hand_r", joint_id=4, cfg=spec["hand_r_cfg"]))

    if "hand_l_cfg" in spec:
        out_meshes.append(build_sculpted_hand("hand_l", joint_id=5, cfg=spec["hand_l_cfg"]))

    return out_meshes


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    hands_jpg_path = os.path.join(WEAPONS_DIR, "knife", "skin_hands.jpg")
    with open(hands_jpg_path, "rb") as f:
        hands_jpg = f.read()

    for spec in WEAPON_SPECS:
        src_dir = os.path.join(WEAPONS_DIR, spec["src_dir"])
        md3_path = os.path.join(src_dir, "tris_high.md3")
        wpn_jpg_path = os.path.join(src_dir, "skin_weapon.jpg")
        with open(wpn_jpg_path, "rb") as f:
            wpn_jpg = f.read()

        md3_meshes, muzzle = parse_md3_frame0(md3_path)
        meshes = assemble_weapon_meshes(md3_meshes, spec)
        out_path = os.path.join(OUT_DIR, f"{spec['name']}.glb")
        total_bytes, tris = write_glb(out_path, meshes, muzzle, spec, wpn_jpg, hands_jpg)
        prim_summary = ", ".join(f"{m['name']}:{len(m['indices'])//3}t" for m in meshes)
        print(f"Built {spec['name']:8s}.glb -> {tris:4d} tris | {len(meshes)} prims ({prim_summary}) | {total_bytes / 1024.0:6.1f} KB")


if __name__ == "__main__":
    main()
