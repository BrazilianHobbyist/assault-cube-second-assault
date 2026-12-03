#!/usr/bin/env python3
"""
Rework AssaultCube's 3rd-person player/bot model and world weapon MD2 assets.

Generates:
  - packages/models/playermodels/tris.md2 (anatomical pose/joint rework + UV-preserving Loop subdivision)
  - packages/models/playermodels/md2.cfg (updated tag_head vertex indices)
  - packages/models/weapons/*/world/tris.md2 (aligned grips, two-handed poses, fixed death frames)

Preserves:
  - All 198 MD2 animation frame names and indices
  - Exact UV island regions for 100% compatibility with CLA, RVSF, and custom skins
  - Closed 0-boundary, 0-nonmanifold topology for stencil shadows
  - World-space scale (mdlscale 155, mdltrans 2 2 24) and tag_muzzle (+X tip)
"""

import collections
import math
import os
import struct
import subprocess
import sys

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLAYER_MD2 = os.path.join(REPO_ROOT, "packages", "models", "playermodels", "tris.md2")
PLAYER_CFG = os.path.join(REPO_ROOT, "packages", "models", "playermodels", "md2.cfg")

WEAPONS_TWOHAND = ("assault", "carbine", "sniper", "shotgun", "subgun")
WEAPONS_ONEHAND = ("pistol", "knife", "grenade")
ALL_WEAPONS = WEAPONS_TWOHAND + WEAPONS_ONEHAND


# ---------------------------------------------------------------------------
# Vector math helpers
# ---------------------------------------------------------------------------
def vadd(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def vsub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def vmul(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def vlerp(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


def vdot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def vcross(a, b):
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def vlen(a):
    return math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])


def vnorm(a, fallback=(1.0, 0.0, 0.0)):
    ln = vlen(a)
    if ln < 1e-8:
        return fallback
    return (a[0] / ln, a[1] / ln, a[2] / ln)


def vmean(pts):
    n = len(pts)
    if n == 0:
        return (0.0, 0.0, 0.0)
    return (sum(p[0] for p in pts) / n, sum(p[1] for p in pts) / n, sum(p[2] for p in pts) / n)


def ortho_basis(forward, up_hint=(0.0, 0.0, 1.0)):
    """Build orthonormal right-handed basis (f, right, up)."""
    f = vnorm(forward, (1.0, 0.0, 0.0))
    if abs(vdot(f, up_hint)) > 0.96:
        up_hint = (0.0, 1.0, 0.0) if abs(f[1]) < 0.9 else (1.0, 0.0, 0.0)
    r = vnorm(vcross(f, up_hint), (0.0, -1.0, 0.0))
    u = vnorm(vcross(r, f), (0.0, 0.0, 1.0))
    return f, r, u


def solve_two_bone_ik(shoulder, target_wrist, len1, len2, pole_hint):
    """Analytical 2-bone IK returning (elbow_pos, wrist_pos)."""
    diff = vsub(target_wrist, shoulder)
    dist = vlen(diff)
    max_reach = (len1 + len2) * 0.985
    min_reach = max(abs(len1 - len2) * 1.05, 0.5)
    if dist < 1e-5:
        d = (1.0, 0.0, 0.0)
        dist = min_reach
    else:
        d = vmul(diff, 1.0 / dist)
    clamped = max(min_reach, min(max_reach, dist))
    wrist = vadd(shoulder, vmul(d, clamped))

    # Law of cosines for shoulder->elbow angle
    cos_a = (len1 * len1 + clamped * clamped - len2 * len2) / (2.0 * len1 * clamped)
    cos_a = max(-1.0, min(1.0, cos_a))
    sin_a = math.sqrt(max(0.0, 1.0 - cos_a * cos_a))

    # Bend direction orthogonal to d toward pole_hint
    to_pole = vsub(pole_hint, shoulder)
    bend = vsub(to_pole, vmul(d, vdot(to_pole, d)))
    if vlen(bend) < 1e-5:
        bend = vcross(d, (0.0, 0.0, 1.0))
        if vlen(bend) < 1e-5:
            bend = (0.0, 1.0, 0.0)
    bend = vnorm(bend)
    elbow = vadd(shoulder, vadd(vmul(d, len1 * cos_a), vmul(bend, len1 * sin_a)))
    return elbow, wrist


# ---------------------------------------------------------------------------
# MD2 reader / writer (matches source/src/md2.h conventions)
# ---------------------------------------------------------------------------
def read_md2(path_or_bytes, is_bytes=False):
    if is_bytes:
        data = path_or_bytes
    else:
        with open(path_or_bytes, "rb") as f:
            data = f.read()
    hdr = struct.unpack("<17i", data[:68])
    (
        magic,
        ver,
        sw,
        sh,
        fsize,
        nskins,
        nverts,
        ntc,
        ntris,
        ngl,
        nframes,
        oskins,
        otc,
        otris,
        oframes,
        ogl,
        oend,
    ) = hdr
    assert magic == 844121161 and ver == 8, f"Invalid MD2 header: {magic}, {ver}"

    skins = [data[oskins + i * 64 : oskins + (i + 1) * 64] for i in range(nskins)]
    texcoords = [struct.unpack("<2h", data[otc + i * 4 : otc + (i + 1) * 4]) for i in range(ntc)]
    tris = [struct.unpack("<6H", data[otris + i * 12 : otris + (i + 1) * 12]) for i in range(ntris)]

    # Read glcommands so we preserve exact float UVs from existing files
    glcmds = struct.unpack(f"<{ngl}i", data[ogl : ogl + ngl * 4])
    gl_tris = []
    gl_uv_per_tc_key = {}
    pos = 0
    while pos < len(glcmds) and glcmds[pos] != 0:
        nv = glcmds[pos]
        pos += 1
        isfan = nv < 0
        if isfan:
            nv = -nv
        seq = []
        for _ in range(nv):
            ui, vi, vind = glcmds[pos : pos + 3]
            pos += 3
            u = struct.unpack("<f", struct.pack("<i", ui))[0]
            v = struct.unpack("<f", struct.pack("<i", vi))[0]
            seq.append((u, v, vind))
        for i in range(nv - 2):
            if isfan:
                tri_v = (seq[0], seq[i + 1], seq[i + 2])
            else:
                tri_v = tuple(seq[i + (1 - (k - 1)) + 1] if (i & 1 and k) else seq[i + k] for k in range(3))
            gl_tris.append(tri_v)

    frames = []
    for fi in range(nframes):
        off = oframes + fi * fsize
        sx, sy, sz, tx, ty, tz = struct.unpack("<6f", data[off : off + 24])
        name_raw = data[off + 24 : off + 40]
        name = name_raw.split(b"\x00", 1)[0].decode("ascii", "replace")
        verts = []
        for vi in range(nverts):
            vx, vy, vz, ni = struct.unpack("<4B", data[off + 40 + vi * 4 : off + 44 + vi * 4])
            # md2.h negates Y on load: (x, -y, z). Work in md2.h space!
            verts.append((vx * sx + tx, -(vy * sy + ty), vz * sz + tz))
        frames.append((name, verts))

    return {
        "skinwidth": sw,
        "skinheight": sh,
        "skins": skins,
        "texcoords": texcoords,
        "tris": tris,
        "gl_tris": gl_tris,
        "frames": frames,
    }


def load_base_from_git_or_disk(relpath):
    """Read original pre-rework asset from the commit immediately before rework_thirdperson_models.py was added."""
    abspath = os.path.join(REPO_ROOT, relpath)
    git_rel = relpath.replace("\\", "/")
    try:
        rev_res = subprocess.run(
            ["git", "rev-list", "--reverse", "HEAD", "--", "tools/rework_thirdperson_models.py"],
            cwd=REPO_ROOT,
            capture_output=True,
            text=True,
            check=True,
        )
        rework_commits = [c.strip() for c in rev_res.stdout.splitlines() if c.strip()]
        base_rev = f"{rework_commits[0]}~1" if rework_commits else "HEAD"
        res = subprocess.run(
            ["git", "show", f"{base_rev}:{git_rel}"],
            cwd=REPO_ROOT,
            capture_output=True,
            check=True,
        )
        return read_md2(res.stdout, is_bytes=True)
    except Exception:
        return read_md2(abspath)


# Compact Quake2 162-normal table approximation (icosphere directions)
def build_q2_normals():
    # Standard golden-spiral 162 unit normals for compatibility normalindex
    normals = []
    n = 162
    phi = math.pi * (3.0 - math.sqrt(5.0))
    for i in range(n):
        y = 1.0 - (i / float(n - 1)) * 2.0
        r = math.sqrt(max(0.0, 1.0 - y * y))
        theta = phi * i
        normals.append((math.cos(theta) * r, math.sin(theta) * r, y))
    return normals


Q2_NORMS = build_q2_normals()


def quantize_normal(n):
    best_i = 0
    best_d = -2.0
    nx, ny, nz = n
    # md2 raw space negates Y back
    ny = -ny
    for i, (ax, ay, az) in enumerate(Q2_NORMS):
        d = nx * ax + ny * ay + nz * az
        if d > best_d:
            best_d = d
            best_i = i
    return best_i


def compute_vertex_normals(verts, tris_vonly):
    acc = [[0.0, 0.0, 0.0] for _ in range(len(verts))]
    for v0, v1, v2 in tris_vonly:
        e1 = vsub(verts[v1], verts[v0])
        e2 = vsub(verts[v2], verts[v0])
        fn = vcross(e1, e2)
        for vi in (v0, v1, v2):
            acc[vi][0] += fn[0]
            acc[vi][1] += fn[1]
            acc[vi][2] += fn[2]
    return [vnorm(tuple(a), (0.0, 0.0, 1.0)) for a in acc]


def write_md2(path, sw, sh, skins, uvs_float, tris_v_uv, frames):
    """
    Write a valid MD2 binary file.
    tris_v_uv: list of ((v0, v1, v2), (uv0, uv1, uv2))
    uvs_float: list of (u, v) in [0, 1]
    frames: list of (name_str, [(x, y, z), ...]) in md2.h space (Y negated on write)
    """
    nverts = len(frames[0][1])
    ntc = len(uvs_float)
    ntris = len(tris_v_uv)
    nframes = len(frames)
    nskins = max(1, len(skins))
    if not skins:
        skins = [b"skin.jpg".ljust(64, b"\x00")]

    # Texcoords lump (short s, t)
    tc_bytes = bytearray()
    for u, v in uvs_float:
        s = int(round(u * sw))
        t = int(round(v * sh))
        tc_bytes += struct.pack("<2h", s, t)

    # Triangles lump
    tri_bytes = bytearray()
    for (v0, v1, v2), (t0, t1, t2) in tris_v_uv:
        tri_bytes += struct.pack("<6H", v0, v1, v2, t0, t1, t2)

    # GL commands: emit +3 per triangle for zero winding ambiguity in md2.h::gentcverts
    gl_ints = []
    for (v0, v1, v2), (t0, t1, t2) in tris_v_uv:
        gl_ints.append(3)
        for vi, ti in ((v0, t0), (v1, t1), (v2, t2)):
            u, v = uvs_float[ti]
            ui = struct.unpack("<i", struct.pack("<f", u))[0]
            vi_f = struct.unpack("<i", struct.pack("<f", v))[0]
            gl_ints.extend((ui, vi_f, vi))
    gl_ints.append(0)
    gl_bytes = struct.pack(f"<{len(gl_ints)}i", *gl_ints)

    tris_vonly = [t[0] for t in tris_v_uv]
    fsize = 40 + 4 * nverts
    frame_bytes = bytearray()
    for fname, verts in frames:
        norms = compute_vertex_normals(verts, tris_vonly)
        # Convert from md2.h space back to raw MD2 (negate Y)
        raw = [(x, -y, z) for (x, y, z) in verts]
        mins = [min(p[k] for p in raw) for k in range(3)]
        maxs = [max(p[k] for p in raw) for k in range(3)]
        scales = [max((maxs[k] - mins[k]) / 255.0, 1e-6) for k in range(3)]
        name_b = fname.encode("ascii", "replace")[:15].ljust(16, b"\x00")
        frame_bytes += struct.pack("<6f", scales[0], scales[1], scales[2], mins[0], mins[1], mins[2])
        frame_bytes += name_b
        for vi, (rx, ry, rz) in enumerate(raw):
            qx = max(0, min(255, int(round((rx - mins[0]) / scales[0]))))
            qy = max(0, min(255, int(round((ry - mins[1]) / scales[1]))))
            qz = max(0, min(255, int(round((rz - mins[2]) / scales[2]))))
            ni = quantize_normal(norms[vi])
            frame_bytes += struct.pack("<4B", qx, qy, qz, ni)

    oskins = 68
    otc = oskins + nskins * 64
    otris = otc + len(tc_bytes)
    oframes = otris + len(tri_bytes)
    ogl = oframes + len(frame_bytes)
    oend = ogl + len(gl_bytes)

    hdr = struct.pack(
        "<17i",
        844121161,
        8,
        sw,
        sh,
        fsize,
        nskins,
        nverts,
        ntc,
        ntris,
        len(gl_ints),
        nframes,
        oskins,
        otc,
        otris,
        oframes,
        ogl,
        oend,
    )

    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(hdr)
        for s in skins:
            f.write(s[:64].ljust(64, b"\x00"))
        f.write(tc_bytes)
        f.write(tri_bytes)
        f.write(frame_bytes)
        f.write(gl_bytes)


def simulate_gentcverts(uvs_float, tris_v_uv):
    """Exact replica of md2.h::gentcverts to recover m.numverts tcvert positions."""
    tchash = {}
    tcverts = []
    vindexes = []
    for (v0, v1, v2), (t0, t1, t2) in tris_v_uv:
        for vi, ti in ((v0, t0), (v1, t1), (v2, t2)):
            u, v = uvs_float[ti]
            ui = struct.unpack("<i", struct.pack("<f", u))[0]
            vi_f = struct.unpack("<i", struct.pack("<f", v))[0]
            key = (ui, vi_f, vi)
            if key not in tchash:
                tchash[key] = len(tcverts)
                tcverts.append((u, v))
                vindexes.append(vi)
    return tcverts, vindexes


# ---------------------------------------------------------------------------
# Player model anatomical rework + UV-preserving Loop subdivision
# ---------------------------------------------------------------------------
L_ARM_START, L_ARM_END = 200, 240
R_ARM_START, R_ARM_END = 240, 280

L_SHLD_RING = [226, 227, 239, 224, 225, 214, 215, 216, 202, 207]
L_UPPER_RING = [200, 201, 206, 208, 209, 210]
L_ELBOW_RING = [203, 204, 205, 211, 212, 213, 217, 218, 219]
L_WRIST_RING = [220, 221, 222, 223]
L_HAND_RING = [228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238]

R_SHLD_RING = [266, 267, 268, 264, 265, 254, 255, 256, 242, 247]
R_UPPER_RING = [240, 241, 246, 248, 249, 250]
R_ELBOW_RING = [243, 244, 245, 251, 252, 253, 257, 258, 259]
R_WRIST_RING = [260, 261, 262, 263]
R_HAND_RING = [269, 270, 271, 272, 273, 274, 275, 276, 277, 278, 279]

# Torso shoulder socket vertices (in comp0 0..199)
TORSO_L_SOCKET = [11, 14, 31, 19, 6, 10]
TORSO_R_SOCKET = [40, 43, 42, 38, 28, 36]


def build_arm_template(verts0, ring_list):
    """
    Parameterize each arm vertex in canonical local bone segments:
    Returns dict vi -> (seg_id, s_t, local_r, local_u, hand_offset)
    where seg_id: 0=shoulder->elbow, 1=elbow->wrist, 2=wrist->hand
    """
    shld_ring, upper_ring, elbow_ring, wrist_ring, hand_ring = ring_list
    S = vmean([verts0[i] for i in shld_ring[:3]])
    E = vmean([verts0[i] for i in elbow_ring])
    W = vmean([verts0[i] for i in wrist_ring])
    H = vmean([verts0[i] for i in hand_ring])

    len1 = max(vlen(vsub(E, S)), 6.0)
    len2 = max(vlen(vsub(W, E)), 5.0)
    len_h = max(vlen(vsub(H, W)), 2.5)

    # Canonical basis for upper arm, forearm, hand
    f1, r1, u1 = ortho_basis(vsub(E, S), (1.0, 0.0, 0.0))
    f2, r2, u2 = ortho_basis(vsub(W, E), (0.0, 0.0, 1.0))
    f3, r3, u3 = ortho_basis(vsub(H, W), (0.0, 0.0, 1.0))

    template = {}
    for vi in shld_ring + upper_ring + elbow_ring + wrist_ring + hand_ring:
        p = verts0[vi]
        if vi in shld_ring or vi in upper_ring:
            d = vsub(p, S)
            t = max(0.0, min(1.0, vdot(d, f1) / len1))
            if vi in shld_ring[:3]:
                t = 0.0
            rad_r = vdot(d, r1)
            rad_u = vdot(d, u1)
            # Clamp overly jagged shoulder/bicep flare to clean anatomical sleeve radius
            mag = math.hypot(rad_r, rad_u)
            if mag > 2.6:
                scale = 2.4 / mag
                rad_r *= scale
                rad_u *= scale
            template[vi] = ("upper", t, rad_r, rad_u, vi in shld_ring[:3])
        elif vi in elbow_ring or vi in wrist_ring:
            d = vsub(p, E)
            t = max(0.0, min(1.0, vdot(d, f2) / len2))
            if vi in wrist_ring:
                t = 1.0
            rad_r = vdot(d, r2)
            rad_u = vdot(d, u2)
            mag = math.hypot(rad_r, rad_u)
            target_max = 2.0 - 0.55 * t  # taper elbow -> wrist
            if mag > target_max:
                scale = target_max / mag
                rad_r *= scale
                rad_u *= scale
            template[vi] = ("fore", t, rad_r, rad_u, False)
        else:
            # Hand vertices: sculpted compact tactical glove wrapping grip
            d = vsub(p, W)
            t = max(0.05, min(1.25, vdot(d, f3) / len_h))
            rad_r = vdot(d, r3) * 0.78
            rad_u = vdot(d, u3) * 0.78
            mag = math.hypot(rad_r, rad_u)
            if mag > 1.55:
                scale = 1.55 / mag
                rad_r *= scale
                rad_u *= scale
            template[vi] = ("hand", t, rad_r, rad_u, False)
    return template, len1, len2, len_h


def apply_arm_ik(verts, template, shoulder, target_hand, pole_hint, len1, len2, len_h, hand_forward_hint=None):
    """Reconstruct arm vertices cleanly from shoulder -> elbow -> wrist -> hand."""
    # Wrist sits len_h*0.75 behind target_hand along hand_forward_hint
    if hand_forward_hint is None:
        hand_forward_hint = vsub(target_hand, shoulder)
    hf = vnorm(hand_forward_hint, (1.0, 0.0, 0.0))
    target_wrist = vsub(target_hand, vmul(hf, len_h * 0.72))

    elbow, wrist = solve_two_bone_ik(shoulder, target_wrist, len1, len2, pole_hint)
    hand_end = vadd(wrist, vmul(hf, len_h))

    f1, r1, u1 = ortho_basis(vsub(elbow, shoulder), (1.0, 0.0, 0.0))
    # Align forearm roll continuously with upper arm
    f2, r2, u2 = ortho_basis(vsub(wrist, elbow), u1)
    f3, r3, u3 = ortho_basis(vsub(hand_end, wrist), (0.0, 0.0, 1.0))

    for vi, (seg, t, rr, ru, is_cap) in template.items():
        if seg == "upper":
            base = vlerp(shoulder, elbow, t)
            # Tuck shoulder cap vertices slightly into torso socket for seamless join
            if is_cap:
                rr *= 0.85
                ru *= 0.85
            p = vadd(base, vadd(vmul(r1, rr), vmul(u1, ru)))
        elif seg == "fore":
            base = vlerp(elbow, wrist, t)
            p = vadd(base, vadd(vmul(r2, rr), vmul(u2, ru)))
        else:
            base = vlerp(wrist, hand_end, t)
            p = vadd(base, vadd(vmul(r3, rr), vmul(u3, ru)))
        verts[vi] = p
    return wrist, vlerp(wrist, hand_end, 0.72)


def build_uv_indexed_mesh(mdl):
    """
    Build exact triangle list using float (u, v) from glcommands (falling back to texcoords
    only if glcommands is absent). Guarantees 0.000000 UV drift relative to md2.h::gentcverts.
    """
    sw, sh = mdl["skinwidth"], mdl["skinheight"]
    if mdl["gl_tris"]:
        uv_map = {}
        uvs = []
        tris_v_uv = []
        for tri in mdl["gl_tris"]:
            vs = []
            ts = []
            for u, v, vind in tri:
                key = (round(u, 6), round(v, 6))
                if key not in uv_map:
                    uv_map[key] = len(uvs)
                    uvs.append((u, v))
                vs.append(vind)
                ts.append(uv_map[key])
            tris_v_uv.append((tuple(vs), tuple(ts)))
        return uvs, tris_v_uv
    uvs = [(s / sw, t / sh) for (s, t) in mdl["texcoords"]]
    tris_v_uv = [((tr[0], tr[1], tr[2]), (tr[3], tr[4], tr[5])) for tr in mdl["tris"]]
    return uvs, tris_v_uv


def rework_playermodel():
    mdl = load_base_from_git_or_disk(os.path.join("packages", "models", "playermodels", "tris.md2"))
    orig_frames = mdl["frames"]
    nframes = len(orig_frames)
    assert nframes == 198, f"Expected 198 frames, got {nframes}"

    sw, sh = mdl["skinwidth"], mdl["skinheight"]
    uvs_orig, tris_v_uv = build_uv_indexed_mesh(mdl)

    verts0 = orig_frames[0][1]
    head_mask = [vi < 200 and verts0[vi][2] >= 20.3 for vi in range(280)]
    torso_mask = [vi < 200 and 5.5 <= verts0[vi][2] < 20.3 for vi in range(280)]
    leg_mask = [vi < 200 and verts0[vi][2] < 5.5 for vi in range(280)]
    l_leg_mask = [leg_mask[vi] and verts0[vi][1] < 0.0 for vi in range(280)]
    r_leg_mask = [leg_mask[vi] and verts0[vi][1] >= 0.0 for vi in range(280)]
    boot_sole_mask = [vi < 200 and verts0[vi][2] < -22.5 for vi in range(280)]

    def rotate_z_around(p, origin, deg):
        rad = math.radians(deg)
        c, s = math.cos(rad), math.sin(rad)
        dx, dy = p[0] - origin[0], p[1] - origin[1]
        return (origin[0] + dx * c - dy * s, origin[1] + dx * s + dy * c, p[2])

    def pose_leg(vs, mask, x_shift, z_lift, knee_bend_x=0.0):
        for vi in range(200):
            if not mask[vi]:
                continue
            z0 = verts0[vi][2]
            w_hip = max(0.0, min(1.0, (3.5 - z0) / 9.0))
            w_knee = math.sin(math.pi * max(0.0, min(1.0, (3.5 - z0) / 26.0)))
            x, y, z = vs[vi]
            vs[vi] = (x + x_shift * w_hip + knee_bend_x * w_knee, y, z + z_lift * w_hip)

    l_tmpl, l_len1, l_len2, l_lenh = build_arm_template(verts0, [L_SHLD_RING, L_UPPER_RING, L_ELBOW_RING, L_WRIST_RING, L_HAND_RING])
    r_tmpl, r_len1, r_len2, r_lenh = build_arm_template(verts0, [R_SHLD_RING, R_UPPER_RING, R_ELBOW_RING, R_WRIST_RING, R_HAND_RING])

    # Slightly refine arm lengths for balanced human proportions
    l_len1, l_len2, l_lenh = 9.0, 8.2, 2.5
    r_len1, r_len2, r_lenh = 9.0, 8.2, 2.5

    # Pre-compute grounded & centered stand01 and crstnd01 base references
    stand0_body = list(orig_frames[0][1][:200])
    stand0_centered = list(stand0_body)
    for vi in range(200):
        x, y, z = stand0_centered[vi]
        if head_mask[vi]:
            stand0_centered[vi] = (x + 0.4, y - 0.85, z)
        elif torso_mask[vi]:
            z_w = max(0.0, min(1.0, (z - 5.0) / 14.0))
            stand0_centered[vi] = (x + 0.4 * z_w, y - 0.65 * z_w, z)

    crstnd0_body = list(orig_frames[135][1][:200])
    crstnd0_centered = list(crstnd0_body)
    for vi in range(200):
        x, y, z = crstnd0_centered[vi]
        h_w = max(0.0, min(1.0, (z + 22.0) / 26.0))
        crstnd0_centered[vi] = (x + 1.2 * h_w, y - 3.9 * h_w, z)

    # Recoil curve for attack (8 frames: 46..53) & crattak (9 frames: 160..168)
    stand_recoil = [0.0, -1.05, -1.35, -0.90, -0.45, -0.18, -0.04, 0.0]
    stand_rise = [0.0, 0.60, 0.75, 0.50, 0.24, 0.08, 0.0, 0.0]
    cr_recoil = [0.0, -0.95, -1.25, -0.85, -0.45, -0.22, -0.08, -0.02, 0.0]
    cr_rise = [0.0, 0.55, 0.70, 0.45, 0.20, 0.06, 0.0, 0.0, 0.0]

    # Store hand centers for weapon alignment
    hand_records = []
    sculpted_base_frames = []

    for fi in range(nframes):
        fname, fverts = orig_frames[fi]
        vs = list(fverts)

        # 1. Smooth & athletic run cycle (40..45): tone down Quake2 airborne leap & hyper-extended back kick
        if 40 <= fi <= 45:
            k = fi - 40
            phase = 2.0 * math.pi * k / 6.0
            flight_drop = -1.9 if k in (0, 3) else (-0.25 if k in (2, 5) else 0.0)
            bob_corr = 0.35 * math.sin(phase * 2.0)
            for vi in range(200):
                x, y, z = vs[vi]
                if leg_mask[vi] and x < -16.5:
                    x = -16.5 + (x + 16.5) * 0.42
                if head_mask[vi]:
                    vs[vi] = (x - 2.0, y - 0.65, z + flight_drop + bob_corr)
                elif torso_mask[vi]:
                    z_w = max(0.0, min(1.0, (z - 5.0) / 14.0))
                    vs[vi] = (x - 1.8 * z_w, y - 0.55 * z_w, z + flight_drop + bob_corr * z_w)
                else:
                    vs[vi] = (x, y, z + flight_drop)

        # 2. Replace choppy stand attack (46..53) & crouch attack (160..168) body lunge
        elif 46 <= fi <= 53:
            k = fi - 46
            rec = stand_recoil[k]
            for vi in range(200):
                p = stand0_body[vi]
                if torso_mask[vi] or head_mask[vi]:
                    z_w = max(0.0, min(1.0, (p[2] - 4.0) / 18.0))
                    vs[vi] = (p[0] + 0.9 + rec * 0.45 * z_w, p[1] - 0.5 * z_w, p[2] + stand_rise[k] * 0.2 * z_w)
                else:
                    vs[vi] = p

        # 3. Hitbox-accurate tactical jump (66..68) & athletic knee-bend landing (69..71)
        elif 66 <= fi <= 68:
            k = fi - 66
            dx_t = (1.2, 2.0, 1.5)[k]
            dz_t = (1.3, 2.1, 0.9)[k]
            for vi in range(200):
                p = stand0_centered[vi]
                if torso_mask[vi] or head_mask[vi]:
                    z_w = max(0.0, min(1.0, (p[2] - 4.0) / 18.0))
                    vs[vi] = (p[0] + dx_t * z_w, p[1], p[2] + dz_t * z_w)
                else:
                    vs[vi] = p
            pose_leg(vs, l_leg_mask, (3.2, 1.5, 1.0)[k], (8.5, 9.2, 4.5)[k], (5.5, 6.5, 3.5)[k])
            pose_leg(vs, r_leg_mask, (-2.8, 2.2, 2.5)[k], (3.5, 8.2, 5.8)[k], (-1.5, 3.5, 4.5)[k])

        elif 69 <= fi <= 71:
            k = fi - 69
            land_t = (0.42, 0.18, 0.04)[k]
            for vi in range(200):
                vs[vi] = vlerp(stand0_centered[vi], crstnd0_centered[vi], land_t)

        # 4. Grenade overhand throw (112..122, ANIM_WAVE) & pin-pull/cook windup (123..134, ANIM_POINT)
        elif 112 <= fi <= 122:
            k = fi - 112
            throw_yaw = (-10.0, -1.0, 12.0, 10.0, 5.0, 2.5, 1.0, 0.4, 0.0, 0.0, 0.0)[k]
            throw_lean = (-1.0, 1.2, 2.1, 1.5, 0.7, 0.3, 0.1, 0.0, 0.0, 0.0, 0.0)[k]
            throw_dip = (0.0, 0.3, -0.3, -0.5, -0.3, -0.1, 0.0, 0.0, 0.0, 0.0, 0.0)[k]
            pivot = (0.0, 0.0, 6.0)
            for vi in range(200):
                p = stand0_centered[vi]
                if torso_mask[vi]:
                    z_w = max(0.0, min(1.0, (p[2] - 4.0) / 14.0))
                    rp = rotate_z_around(p, pivot, throw_yaw * z_w)
                    vs[vi] = (rp[0] + throw_lean * z_w, rp[1], rp[2] + throw_dip * z_w)
                elif head_mask[vi]:
                    rp = rotate_z_around(p, pivot, throw_yaw * 0.25)
                    vs[vi] = (rp[0] + throw_lean * 0.85, rp[1], rp[2] + throw_dip)
                else:
                    vs[vi] = p

        elif 123 <= fi <= 134:
            k = fi - 123
            cook_t = min(1.0, k / 3.0)
            cook_yaw = -10.0 * cook_t
            cook_lean = -1.0 * cook_t
            pivot = (0.0, 0.0, 6.0)
            for vi in range(200):
                p = stand0_centered[vi]
                if torso_mask[vi]:
                    z_w = max(0.0, min(1.0, (p[2] - 4.0) / 14.0))
                    rp = rotate_z_around(p, pivot, cook_yaw * z_w)
                    vs[vi] = (rp[0] + cook_lean * z_w, rp[1], rp[2])
                elif head_mask[vi]:
                    rp = rotate_z_around(p, pivot, cook_yaw * 0.20)
                    vs[vi] = (rp[0] + cook_lean * 0.75, rp[1], rp[2])
                else:
                    vs[vi] = p

        # 5. Balanced crouch walk (154..159) with grounded alternating steps and smooth bob
        elif 154 <= fi <= 159:
            k = fi - 154
            phase = 2.0 * math.pi * k / 6.0
            bob_z = 0.65 * math.sin(phase * 2.0)
            for vi in range(200):
                p = crstnd0_centered[vi]
                if torso_mask[vi] or head_mask[vi]:
                    z_w = max(0.0, min(1.0, (p[2] + 8.0) / 20.0))
                    vs[vi] = (p[0] + 1.4 * z_w, p[1], p[2] + bob_z * z_w)
                else:
                    vs[vi] = p
            step_l = 5.2 * math.sin(phase)
            step_r = -5.2 * math.sin(phase)
            lift_l = max(0.0, 2.3 * math.cos(phase))
            lift_r = max(0.0, -2.3 * math.cos(phase))
            pose_leg(vs, l_leg_mask, -3.5 + step_l, lift_l - 0.1, 1.5 * math.cos(phase))
            pose_leg(vs, r_leg_mask, 4.0 + step_r, lift_r - 0.15, -1.5 * math.cos(phase))

        elif 160 <= fi <= 168:
            k = fi - 160
            rec = cr_recoil[k]
            for vi in range(200):
                p = crstnd0_body[vi]
                if torso_mask[vi] or head_mask[vi]:
                    z_w = max(0.0, min(1.0, (p[2] + 8.0) / 18.0))
                    vs[vi] = (p[0] + 1.0 + rec * 0.40 * z_w, p[1], p[2] + cr_rise[k] * 0.2 * z_w)
                else:
                    vs[vi] = p

        # 6. Center remaining crouching animations (135..153, 169..172) to remove +Y sideways drift
        if (135 <= fi <= 153) or (160 <= fi <= 172):
            for vi in range(200):
                x, y, z = vs[vi]
                h_w = max(0.0, min(1.0, (z + 22.0) / 26.0))
                vs[vi] = (x + 1.2 * h_w, y - 3.9 * h_w, z)

        # 7. Mildly center torso/head in standing idle/attack so head aligns over center
        if fi <= 39 or (46 <= fi <= 53):
            for vi in range(200):
                x, y, z = vs[vi]
                if head_mask[vi]:
                    vs[vi] = (x + 0.4, y - 0.85, z)
                elif torso_mask[vi]:
                    z_w = max(0.0, min(1.0, (z - 5.0) / 14.0))
                    vs[vi] = (x + 0.4 * z_w, y - 0.65 * z_w, z)

        # 4. Compute torso shoulder sockets & chest center
        l_sock_raw = vmean([vs[i] for i in TORSO_L_SOCKET])
        r_sock_raw = vmean([vs[i] for i in TORSO_R_SOCKET])
        chest_ctr = vlerp(l_sock_raw, r_sock_raw, 0.5)
        # Tuck sockets slightly inward toward spine/neck for seamless deltoid overlap
        S_L = vlerp(l_sock_raw, chest_ctr, 0.14)
        S_R = vlerp(r_sock_raw, chest_ctr, 0.14)

        # Original hand centers for subtle organic motion preservation
        orig_lh = vmean([fverts[i] for i in L_HAND_RING])
        orig_rh = vmean([fverts[i] for i in R_HAND_RING])

        # 5. Solve arm IK per animation clip
        if fi <= 39:
            # Stand idle: subtle breathing sway, crisp two-handed tactical hold
            breath_z = 0.28 * math.sin(2.0 * math.pi * fi / 40.0)
            sway_y = 0.22 * math.sin(2.0 * math.pi * fi / 40.0)
            t_rh = (4.6, 5.5 + sway_y * 0.5, 11.1 + breath_z)
            t_lh = (12.6, 4.9 + sway_y * 0.5, 11.4 + breath_z * 1.1)
            pole_r = (-1.5, 12.0, 7.5)
            pole_l = (4.5, -5.0, 7.5)
            h_dir = vsub(t_lh, t_rh)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, h_dir)
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, h_dir)
            mode = "twohand"

        elif 40 <= fi <= 45:
            # Run cycle: smooth tactical sprint holding rifle across chest
            phase = 2.0 * math.pi * (fi - 40) / 6.0
            bob_z = 0.85 * math.sin(phase * 2.0)
            sway_y = 1.9 * math.sin(phase)
            t_rh = (8.0, 4.0 + sway_y * 0.65, 9.7 + bob_z)
            t_lh = (11.5, -4.3 + sway_y * 0.85, 9.9 + bob_z * 0.9)
            pole_r = (0.5, 12.0, 8.0)
            pole_l = (2.5, -11.5, 8.0)
            h_dir = vsub(t_lh, t_rh)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, h_dir)
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, h_dir)
            mode = "twohand"

        elif 46 <= fi <= 53:
            # Standing attack: crisp shoulder-braced recoil
            k = fi - 46
            t_rh = (4.8 + stand_recoil[k], 5.5, 11.3 + stand_rise[k] * 0.6)
            t_lh = (12.8 + stand_recoil[k] * 0.85, 4.9, 11.6 + stand_rise[k])
            pole_r = (-1.5, 12.0, 7.5)
            pole_l = (4.5, -5.0, 7.5)
            h_dir = vsub(t_lh, t_rh)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, h_dir)
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, h_dir)
            mode = "twohand"

        elif 54 <= fi <= 65:
            # Pain flinch: keep weapon gripped while torso recoils
            d_off = (S_R[0] + 6.5, S_R[1] - 6.0, S_R[2] - 20.0)
            t_rh = (4.2 + d_off[0] * 0.4, 5.6, 11.0 + d_off[2] * 0.35)
            t_lh = (12.0 + d_off[0] * 0.4, 4.8, 11.5 + d_off[2] * 0.35)
            pole_r = (-2.0, 12.0, 7.0)
            pole_l = (4.0, -5.0, 7.5)
            h_dir = vsub(t_lh, t_rh)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, h_dir)
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, h_dir)
            mode = "twohand"

        elif 66 <= fi <= 68:
            # Jump (66..68): athletic tucked airborne weapon ready
            k = fi - 66
            dz = chest_ctr[2] - 18.5
            dx = chest_ctr[0] + 2.5
            lift_z = (1.1, 1.8, 0.7)[k]
            t_rh = (5.2 + dx * 0.4, 5.4, 11.4 + dz * 0.8 + lift_z)
            t_lh = (13.2 + dx * 0.4, 4.6, 11.8 + dz * 0.8 + lift_z)
            pole_r = (-1.0, 12.0, 8.0 + dz * 0.8)
            pole_l = (4.5, -5.5, 8.0 + dz * 0.8)
            h_dir = vsub(t_lh, t_rh)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, h_dir)
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, h_dir)
            mode = "twohand"

        elif 69 <= fi <= 71:
            # Land (69..71): knee-bend absorption with weapon dipping naturally under inertia
            k = fi - 69
            dz = chest_ctr[2] - 18.5
            dip_z = (-1.6, -0.65, -0.15)[k]
            t_rh = (5.0, 5.5, 11.0 + dz * 0.82 + dip_z)
            t_lh = (13.0, 4.8, 11.3 + dz * 0.82 + dip_z)
            pole_r = (-1.5, 12.0, 7.2 + dz * 0.75)
            pole_l = (4.5, -5.2, 7.2 + dz * 0.75)
            h_dir = vsub(t_lh, t_rh)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, h_dir)
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, h_dir)
            mode = "twohand"

        elif 72 <= fi <= 83:
            # Flip (unused in gameplay): clean twohand ready
            t_rh = (5.0, 5.5, 11.2)
            t_lh = (13.0, 4.9, 11.5)
            pole_r = (-1.5, 12.0, 7.5)
            pole_l = (4.5, -5.0, 7.5)
            h_dir = vsub(t_lh, t_rh)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, h_dir)
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, h_dir)
            mode = "twohand"

        elif 112 <= fi <= 122:
            # Grenade Overhand Throw (ANIM_WAVE): coiled windup -> whip overhead -> release -> recover
            k = fi - 112
            if k == 0:
                t_rh = (9.5, 5.0, 13.2)
                t_lh = (1.8, -7.0, 23.0)
                pole_l = (-3.0, -12.0, 15.0)
            elif k == 1:
                t_rh = (7.2, 5.6, 12.0)
                t_lh = (9.2, -3.2, 26.2)
                pole_l = (1.0, -10.0, 18.0)
            elif k == 2:
                t_rh = (4.5, 6.2, 10.6)
                t_lh = (16.8, 1.6, 18.6)
                pole_l = (5.5, -7.5, 14.0)
            elif k == 3:
                t_rh = (4.0, 6.0, 10.4)
                t_lh = (15.4, 4.8, 10.8)
                pole_l = (5.0, -6.0, 9.0)
            elif k == 4:
                t_rh = (4.2, 5.8, 10.6)
                t_lh = (13.0, 5.5, 9.2)
                pole_l = (4.5, -5.5, 8.0)
            else:
                u = (k - 4) / 6.0
                s = u * u * (3.0 - 2.0 * u)
                t_rh = vlerp((4.2, 5.8, 10.6), (4.6, 5.5, 11.1), s)
                t_lh = vlerp((13.0, 5.5, 9.2), (12.6, 4.9, 11.4), s)
                pole_l = (4.5, -5.2, 7.8)
            pole_r = (-1.2, 12.0, 8.0)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, (1.0, -0.1, 0.05))
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, vsub(t_lh, S_L))
            mode = "nade_throw"

        elif 123 <= fi <= 134:
            # Grenade Pin-Pull & Cook Windup (ANIM_POINT): pull pin -> draw back & hold coiled
            k = fi - 123
            if k == 0:
                t_rh = (4.6, 5.5, 11.1)
                t_lh = (12.6, 4.9, 11.4)
                pole_l = (4.5, -5.0, 7.5)
            elif k == 1:
                t_rh = (8.2, 3.6, 14.2)
                t_lh = (10.2, 2.0, 15.2)
                pole_l = (3.5, -7.5, 10.5)
            elif k == 2:
                t_rh = (9.2, 5.0, 13.0)
                t_lh = (3.5, -5.8, 21.5)
                pole_l = (-1.0, -11.5, 14.5)
            else:
                tremor = 0.25 * math.sin(2.0 * math.pi * (k - 3) / 9.0)
                t_rh = (9.5, 5.0, 13.2 + tremor * 0.4)
                t_lh = (1.8, -7.0, 23.0 + tremor)
                pole_l = (-3.0, -12.0, 15.0)
            pole_r = (-1.2, 12.0, 8.2)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, (1.0, -0.1, 0.05))
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, vsub(t_lh, S_L))
            mode = "nade_cook"

        elif 84 <= fi <= 111:
            # Salute (84..94, CS_LAGGED) & Taunt (95..111): RH holds weapon steady, LH gestures
            t_rh = (5.2, 5.6, 10.8)
            pole_r = (-1.2, 12.0, 7.5)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, (1.0, -0.1, 0.05))
            # Keep original gesture trajectory for LH relative to seated S_L
            orig_ls = vmean([fverts[i] for i in L_SHLD_RING[:3]])
            shift_l = vsub(S_L, orig_ls)
            t_lh = vadd(orig_lh, shift_l)
            pole_l = (2.0, -9.0, 12.0)
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, vsub(t_lh, S_L))
            mode = "gesture_rh"

        elif 135 <= fi <= 159:
            # Crouch idle (135..153) & crouch walk (154..159)
            dz = chest_ctr[2] - 6.0
            dx = chest_ctr[0] + 4.5
            t_rh = (4.6 + dx * 0.45, 5.5, 0.5 + dz * 0.8)
            t_lh = (12.6 + dx * 0.45, 4.9, 0.8 + dz * 0.8)
            pole_r = (-1.5, 12.0, -3.0 + dz * 0.8)
            pole_l = (4.5, -5.0, -3.0 + dz * 0.8)
            h_dir = vsub(t_lh, t_rh)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, h_dir)
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, h_dir)
            mode = "twohand"

        elif 160 <= fi <= 168:
            # Crouch attack: crisp braced crouched recoil
            k = fi - 160
            t_rh = (4.8 + cr_recoil[k], 5.5, 0.7 + cr_rise[k] * 0.6)
            t_lh = (12.8 + cr_recoil[k] * 0.85, 4.9, 1.0 + cr_rise[k])
            pole_r = (-1.5, 12.0, -3.0)
            pole_l = (4.5, -5.0, -3.0)
            h_dir = vsub(t_lh, t_rh)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, h_dir)
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, h_dir)
            mode = "twohand"

        elif 169 <= fi <= 172:
            # Crouch pain
            t_rh = (2.8, 5.6, 0.8)
            t_lh = (10.8, 4.9, 1.2)
            pole_r = (-2.5, 12.0, -2.5)
            pole_l = (3.5, -5.0, -2.5)
            h_dir = vsub(t_lh, t_rh)
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, h_dir)
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, h_dir)
            mode = "twohand"

        else:
            # Death clips (173..197): seat arm shoulders into torso sockets while keeping collapse
            orig_ls = vmean([fverts[i] for i in L_SHLD_RING[:3]])
            orig_rs = vmean([fverts[i] for i in R_SHLD_RING[:3]])
            shift_l = vsub(S_L, orig_ls)
            shift_r = vsub(S_R, orig_rs)
            t_lh = vadd(orig_lh, shift_l)
            t_rh = vadd(orig_rh, shift_r)
            # Clamp hands above floor
            t_lh = (t_lh[0], t_lh[1], max(-22.5, t_lh[2]))
            t_rh = (t_rh[0], t_rh[1], max(-22.5, t_rh[2]))
            pole_l = vadd(S_L, (0.0, -6.0, 2.0))
            pole_r = vadd(S_R, (0.0, 6.0, 2.0))
            _, rh_c = apply_arm_ik(vs, r_tmpl, S_R, t_rh, pole_r, r_len1, r_len2, r_lenh, vsub(t_rh, S_R))
            _, lh_c = apply_arm_ik(vs, l_tmpl, S_L, t_lh, pole_l, l_len1, l_len2, l_lenh, vsub(t_lh, S_L))
            mode = "death"

        # Ground boot soles cleanly on floor in grounded frames (including ANIM_LAND 69..71)
        if fi <= 65 or (69 <= fi <= 172):
            min_z = min(vs[vi][2] for vi in range(200))
            if min_z < -24.05:
                for vi in range(200):
                    if boot_sole_mask[vi]:
                        vs[vi] = (vs[vi][0], vs[vi][1], max(-24.05, vs[vi][2]))

        # Record body forward vector from torso orientation for death/gesture weapon alignment
        fwd_vec = vnorm(vcross((0.0, 0.0, 1.0), vsub(S_R, S_L)), (1.0, 0.0, 0.0))
        if fwd_vec[0] < 0 and mode != "death":
            fwd_vec = vmul(fwd_vec, -1.0)
        hand_records.append(
            {
                "mode": mode,
                "rh": rh_c,
                "lh": lh_c,
                "sr": S_R,
                "sl": S_L,
                "chest": chest_ctr,
                "fwd": fwd_vec,
            }
        )
        sculpted_base_frames.append((fname, vs))

    # -----------------------------------------------------------------------
    # Stage 2: Crease-weighted UV-preserving Loop Subdivision (280 -> 1102 verts, 548 -> 2192 tris)
    # -----------------------------------------------------------------------
    # Build edge map and 1-ring vertex adjacency on base 280-vert manifold mesh
    edge_opp = collections.defaultdict(list)  # (va, vb) -> [opp_v0, opp_v1]
    v_neighbors = [set() for _ in range(280)]
    for (v0, v1, v2), _ in tris_v_uv:
        for a, b, c in ((v0, v1, v2), (v1, v2, v0), (v2, v0, v1)):
            v_neighbors[a].add(b)
            v_neighbors[a].add(c)
            key = (min(a, b), max(a, b))
            edge_opp[key].append(c)

    unique_edges = sorted(edge_opp.keys())
    edge_to_mid_vi = {e: 280 + idx for idx, e in enumerate(unique_edges)}

    # UV midpoint deduplication per UV island edge
    uv_list = list(uvs_orig)
    uv_edge_mid = {}

    def get_uv_mid(ti0, ti1):
        key = (min(ti0, ti1), max(ti0, ti1))
        if key not in uv_edge_mid:
            u0, v0 = uv_list[ti0]
            u1, v1 = uv_list[ti1]
            uv_edge_mid[key] = len(uv_list)
            uv_list.append((0.5 * (u0 + u1), 0.5 * (v0 + v1)))
        return uv_edge_mid[key]

    new_tris_v_uv = []
    for (v0, v1, v2), (t0, t1, t2) in tris_v_uv:
        m01 = edge_to_mid_vi[(min(v0, v1), max(v0, v1))]
        m12 = edge_to_mid_vi[(min(v1, v2), max(v1, v2))]
        m20 = edge_to_mid_vi[(min(v2, v0), max(v2, v0))]
        u01 = get_uv_mid(t0, t1)
        u12 = get_uv_mid(t1, t2)
        u20 = get_uv_mid(t2, t0)
        new_tris_v_uv.append(((v0, m01, m20), (t0, u01, u20)))
        new_tris_v_uv.append(((m01, v1, m12), (u01, t1, u12)))
        new_tris_v_uv.append(((m20, m12, v2), (u20, u12, t2)))
        new_tris_v_uv.append(((m01, m12, m20), (u01, u12, u20)))

    # Per-vertex Loop smoothing weights (preserve crisp boot soles, hands, shoulder sockets)
    v_smooth_w = []
    for vi in range(280):
        if boot_sole_mask[vi]:
            v_smooth_w.append(0.32)
        elif vi in L_HAND_RING or vi in R_HAND_RING:
            v_smooth_w.append(0.50)
        elif vi in L_SHLD_RING[:3] or vi in R_SHLD_RING[:3]:
            v_smooth_w.append(0.45)
        else:
            v_smooth_w.append(0.88)

    # Subtle anatomical volume inflation mask on subdivided mesh (prevents Loop shrinkage)
    inflate_base = []
    for vi in range(280):
        if head_mask[vi]:
            inflate_base.append(0.22)
        elif torso_mask[vi]:
            inflate_base.append(0.30)
        elif vi >= 200 and vi not in L_HAND_RING and vi not in R_HAND_RING:
            inflate_base.append(0.16)
        elif not boot_sole_mask[vi]:
            inflate_base.append(0.14)
        else:
            inflate_base.append(0.0)

    new_tris_vonly = [t[0] for t in new_tris_v_uv]
    sub_frames = []
    for fi, (fname, base_vs) in enumerate(sculpted_base_frames):
        new_vs = [(0.0, 0.0, 0.0)] * (280 + len(unique_edges))
        # Update original vertices with weighted Loop stencil
        for vi in range(280):
            nbs = v_neighbors[vi]
            n = len(nbs)
            beta = (3.0 / 16.0) if n == 3 else (3.0 / (8.0 * n))
            sum_nb = (
                sum(base_vs[j][0] for j in nbs),
                sum(base_vs[j][1] for j in nbs),
                sum(base_vs[j][2] for j in nbs),
            )
            p_orig = base_vs[vi]
            p_loop = vadd(vmul(p_orig, 1.0 - n * beta), vmul(sum_nb, beta))
            new_vs[vi] = vlerp(p_orig, p_loop, v_smooth_w[vi])

        # Edge midpoint vertices
        for e in unique_edges:
            a, b = e
            opps = edge_opp[e]
            mid = vmul(vadd(base_vs[a], base_vs[b]), 0.5)
            if len(opps) == 2:
                e_loop = vadd(
                    vmul(vadd(base_vs[a], base_vs[b]), 3.0 / 8.0),
                    vmul(vadd(base_vs[opps[0]], base_vs[opps[1]]), 1.0 / 8.0),
                )
                ew = 0.5 * (v_smooth_w[a] + v_smooth_w[b])
                new_vs[edge_to_mid_vi[e]] = vlerp(mid, e_loop, ew)
            else:
                new_vs[edge_to_mid_vi[e]] = mid

        # Subtle outward volume restore along smooth vertex normals
        norms = compute_vertex_normals(new_vs, new_tris_vonly)
        for vi in range(280):
            amt = inflate_base[vi]
            if amt > 0.0:
                new_vs[vi] = vadd(new_vs[vi], vmul(norms[vi], amt))
        for e in unique_edges:
            amt = 0.5 * (inflate_base[e[0]] + inflate_base[e[1]])
            if amt > 0.0:
                mvi = edge_to_mid_vi[e]
                new_vs[mvi] = vadd(new_vs[mvi], vmul(norms[mvi], amt))

        # Re-clamp all grounded vertices (including Loop edge midpoints) to floor
        if fi <= 65 or (69 <= fi <= 172):
            for vi in range(len(new_vs)):
                x, y, z = new_vs[vi]
                if z < -24.05:
                    new_vs[vi] = (x, y, -24.05)

        sub_frames.append((fname, new_vs))

    write_md2(
        PLAYER_MD2,
        sw,
        sh,
        mdl["skins"],
        uv_list,
        new_tris_v_uv,
        sub_frames,
    )

    # Compute accurate tag_head tcvert indices for playermodels/md2.cfg
    tcverts, vindexes = simulate_gentcverts(uv_list, new_tris_v_uv)
    f0_sub = sub_frames[0][1]
    # Target head center (x~0, y~2.6, z~25.3 in frame 0, eye/temple level)
    head_cands = [
        (ti, f0_sub[vi])
        for ti, vi in enumerate(vindexes)
        if vi < 280 and head_mask[vi] and 24.4 <= f0_sub[vi][2] <= 26.8
    ]
    if len(head_cands) < 4:
        head_cands = [
            (ti, f0_sub[vi])
            for ti, vi in enumerate(vindexes)
            if head_mask[vi] if vi < 280
        ]
    # Pick 4 opposite points around head perimeter (front, back, left, right) so their average is exact center
    front_t = max(head_cands, key=lambda item: item[1][0])[0]
    back_t = min(head_cands, key=lambda item: item[1][0])[0]
    right_t = max(head_cands, key=lambda item: item[1][1])[0]
    left_t = min(head_cands, key=lambda item: item[1][1])[0]

    tag_pos_f0 = vmean([f0_sub[vindexes[t]] for t in (front_t, back_t, right_t, left_t)])
    tag_pos_cr = vmean([sub_frames[135][1][vindexes[t]] for t in (front_t, back_t, right_t, left_t)])

    cfg_text = (
        "mdlscale 155\n"
        "mdltrans 2 2 24\n"
        "mdlshadowdist 20\n"
        "mdlcachelimit 16\n\n"
        f"md2tag tag_head {front_t} {back_t} {right_t} {left_t}\n"
    )
    with open(PLAYER_CFG, "w", encoding="utf-8", newline="\n") as f:
        f.write(cfg_text)

    print(
        f"Reworked playermodels/tris.md2: {len(sub_frames[0][1])} verts, {len(new_tris_v_uv)} tris, "
        f"{len(tcverts)} tcverts; tag_head=({front_t},{back_t},{right_t},{left_t}) "
        f"f0={tuple(round(c,2) for c in tag_pos_f0)} cr={tuple(round(c,2) for c in tag_pos_cr)}"
    )
    return hand_records


# ---------------------------------------------------------------------------
# World Weapon Re-alignment & Pose Rework
# ---------------------------------------------------------------------------
def extract_canonical_weapon_frame(wname, verts0):
    """
    Extract canonical (grip_anchor, barrel_forward, barrel_up) from Frame 0
    of a world weapon MD2 in md2.h coordinates.
    """
    if wname in WEAPONS_TWOHAND:
        # In original Frame 0: barrel points from stock (-X) to muzzle (+X)
        front = sorted(verts0, key=lambda v: -v[0])[: max(3, len(verts0) // 10)]
        back = sorted(verts0, key=lambda v: v[0])[: max(3, len(verts0) // 10)]
        p_front = vmean(front)
        p_back = vmean(back)
        fwd = vnorm((p_front[0] - p_back[0], p_front[1] - p_back[1], p_front[2] - p_back[2]))

        # Pistol grip sits in x in [0, 3.5] in original Frame 0 (avoiding curved magazines at x > 6)
        grip_cands = [v for v in verts0 if -0.5 <= v[0] <= 3.5]
        if not grip_cands:
            grip_cands = verts0
        low_z = sorted(grip_cands, key=lambda v: v[2])[: max(4, len(grip_cands) // 5)]
        gx, gy, gz = vmean(low_z)
        # Anchor web of thumb/palm at grip top (~10.5..10.8 in original Frame 0)
        if wname == "assault":
            grip = (2.0, gy, 10.6)
        elif wname in ("carbine", "sniper"):
            grip = (2.2, gy, 10.5)
        elif wname == "shotgun":
            grip = (2.2, gy, 10.4)
        elif wname == "subgun":
            grip = (2.0, gy, 11.7)
        else:
            grip = (gx, gy, gz + 2.0)
        return grip, fwd, (0.0, 0.0, 1.0)

    elif wname == "pistol":
        # Pistol in original f0 points +36 deg right! Fix canonical forward along slide
        front = sorted(verts0, key=lambda v: -v[0])[:4]
        back = sorted(verts0, key=lambda v: v[0])[:4]
        p_front = vmean(front)
        p_back = vmean(back)
        fwd = vnorm(vsub(p_front, p_back))
        low_z = sorted(verts0, key=lambda v: v[2])[:5]
        grip = vmean(low_z)
        grip = (grip[0], grip[1], grip[2] + 1.5)
        return grip, fwd, (0.0, 0.0, 1.0)

    else:
        # knife / grenade: compact hand-held grip at center-bottom
        cx = sum(v[0] for v in verts0) / len(verts0)
        cy = sum(v[1] for v in verts0) / len(verts0)
        low_z = sorted(verts0, key=lambda v: v[2])[:4]
        gz = sum(v[2] for v in low_z) / len(low_z) + 1.5
        return (cx, cy, gz), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0)


def transform_weapon_verts(verts0, src_origin, src_f, src_u, dst_origin, dst_f, dst_u):
    sf, sr, su = ortho_basis(src_f, src_u)
    df, dr, du = ortho_basis(dst_f, dst_u)
    out = []
    for p in verts0:
        d = vsub(p, src_origin)
        lf = vdot(d, sf)
        lr = vdot(d, sr)
        lu = vdot(d, su)
        np = vadd(dst_origin, vadd(vmul(df, lf), vadd(vmul(dr, lr), vmul(du, lu))))
        out.append(np)
    return out


def rework_weapons(hand_records):
    for wname in ALL_WEAPONS:
        relpath = os.path.join("packages", "models", "weapons", wname, "world", "tris.md2")
        abspath = os.path.join(REPO_ROOT, relpath)
        mdl = load_base_from_git_or_disk(relpath)

        sw, sh = mdl["skinwidth"], mdl["skinheight"]
        uvs, tris_v_uv = build_uv_indexed_mesh(mdl)

        verts0 = mdl["frames"][0][1]
        src_grip, src_fwd, src_up = extract_canonical_weapon_frame(wname, verts0)

        new_frames = []
        for fi, (fname, _) in enumerate(mdl["frames"]):
            rec = hand_records[fi]
            mode = rec["mode"]
            rh = rec["rh"]
            lh = rec["lh"]

            if wname in WEAPONS_TWOHAND:
                if mode == "twohand":
                    dst_origin = rh
                    dst_fwd = vnorm(vsub(lh, rh))
                    dst_up = (0.0, 0.0, 1.0)
                    # Add slight muzzle kick pitch on attack peak frames
                    if 47 <= fi <= 49 or 161 <= fi <= 163:
                        dst_fwd = vnorm((dst_fwd[0], dst_fwd[1], dst_fwd[2] + 0.07))
                    elif fi in (50, 164):
                        dst_fwd = vnorm((dst_fwd[0], dst_fwd[1], dst_fwd[2] + 0.03))
                elif mode in ("gesture_rh", "nade_cook", "nade_throw"):
                    # Held steady in right hand while left hand gestures
                    dst_origin = rh
                    dst_fwd = vnorm((1.0, -0.08, 0.04))
                    dst_up = (0.0, 0.0, 1.0)
                else:
                    # Death frames: keep weapon right beside right hand & resting above floor
                    dst_origin = (rh[0], rh[1], max(-23.2, rh[2]))
                    f_dir = rec["fwd"]
                    # Final lying-dead frames lie flat on the ground next to corpse
                    if fi in (177, 183, 189, 197) or fi >= 175:
                        dst_fwd = vnorm((f_dir[0], f_dir[1], 0.05))
                        dst_origin = (rh[0], rh[1], max(-23.0, min(-20.0, rh[2])))
                    else:
                        dst_fwd = vnorm((f_dir[0], f_dir[1], -0.15))
                    dst_up = (0.0, 0.0, 1.0)

            else:
                # One-handed weapons: pistol, knife, grenade
                if mode == "nade_cook":
                    dst_origin = lh
                    dst_fwd = vnorm((0.55, 0.0, 0.84))
                    dst_up = (0.0, 0.0, 1.0)
                elif mode == "nade_throw":
                    dst_origin = lh
                    if fi <= 114:
                        dst_fwd = vnorm((0.85, 0.12, 0.50))
                    else:
                        dst_fwd = vnorm((1.0, 0.0, 0.05))
                    dst_up = (0.0, 0.0, 1.0)
                elif mode == "gesture_rh":
                    # Held in RH while LH salutes/taunts
                    dst_origin = rh
                    dst_fwd = (1.0, 0.0, 0.04)
                    dst_up = (0.0, 0.0, 1.0)
                elif mode == "death":
                    dst_origin = (lh[0], lh[1], max(-23.2, lh[2]))
                    f_dir = rec["fwd"]
                    if fi >= 175:
                        dst_origin = (lh[0], lh[1], max(-23.0, min(-20.5, lh[2])))
                        dst_fwd = vnorm((f_dir[0], f_dir[1], 0.0))
                    else:
                        dst_fwd = vnorm((f_dir[0], f_dir[1], -0.1))
                    dst_up = (0.0, 0.0, 1.0)
                else:
                    # Held cleanly in extended forward hand (LH) pointing STRAIGHT FORWARD (+X)!
                    dst_origin = lh
                    if 40 <= fi <= 45:
                        # Running swing: follow LH forearm forward direction slightly inward
                        dst_fwd = vnorm((1.0, 0.15, -0.05))
                    elif (46 <= fi <= 53) or (160 <= fi <= 168):
                        k_atk = (fi - 46) if fi <= 53 else (fi - 160)
                        if wname == "knife":
                            # Smooth windup -> forward diagonal slash -> recovery
                            knife_dir = (
                                (0.90, -0.10, 0.42),
                                (0.95, 0.15, -0.15),
                                (0.85, 0.25, -0.45),
                                (0.88, 0.20, -0.35),
                                (0.94, 0.12, -0.15),
                                (0.98, 0.05, -0.04),
                                (1.00, 0.00, 0.02),
                                (1.00, 0.00, 0.03),
                                (1.00, 0.00, 0.03),
                            )[k_atk]
                            dst_fwd = vnorm(knife_dir)
                        else:
                            kick_z = (0.04, 0.12, 0.14, 0.10, 0.06, 0.04, 0.03, 0.03, 0.03)[k_atk]
                            dst_fwd = vnorm((1.0, 0.0, kick_z))
                    else:
                        dst_fwd = (1.0, 0.0, 0.03)
                    dst_up = (0.0, 0.0, 1.0)

            wverts = transform_weapon_verts(verts0, src_grip, src_fwd, src_up, dst_origin, dst_fwd, dst_up)
            new_frames.append((fname, wverts))

        write_md2(abspath, sw, sh, mdl["skins"], uvs, tris_v_uv, new_frames)
        f0 = new_frames[0][1]
        f197 = new_frames[197][1]
        xs0 = [v[0] for v in f0]
        ys0 = [v[1] for v in f0]
        zs0 = [v[2] for v in f0]
        xs197 = [v[0] for v in f197]
        print(
            f"Reworked {wname:8s}: {len(f0):3d} verts, {len(tris_v_uv):3d} tris | "
            f"f0 x=[{min(xs0):5.1f},{max(xs0):5.1f}] y=[{min(ys0):4.1f},{max(ys0):4.1f}] z=[{min(zs0):4.1f},{max(zs0):4.1f}] | "
            f"f197 x=[{min(xs197):5.1f},{max(xs197):5.1f}]"
        )


def main():
    hand_records = rework_playermodel()
    rework_weapons(hand_records)
    print("All 3rd-person models reworked successfully.")


if __name__ == "__main__":
    main()
