"""
Neko 3D: pre-renders an original sitting cat as sprite frames for the micro desk buddy.

The cat sits facing the viewer: front legs straight, back legs folded at the sides with their
paws showing, tail wrapped round the feet. It is built from signed-distance shapes that are
smoothly blended, given a slight fur displacement, then ray-marched with numpy. Rays that pass
close to the fur without hitting it become a soft, strand-broken halo, so the outline looks
fluffy rather than plastic. Shading: warm key light with soft shadows, cool fill, sky ambient,
ambient occlusion and a rim light. Each frame is rendered at 2x and downsampled.

Usage:
    python neko3d.py OUT_DIR [--width 200] [--height 240] [--header neko3d_frames.h] [--only GROUPS]

Writes OUT_DIR/neko3d_XX.png (RGBA) and a contact sheet. Convert to LVGL images with png2lvgl.py.
"""
import argparse
import math
import os

import numpy as np
from PIL import Image

# ---------------------------------------------------------------- SDF primitives


def length(v):
    return np.sqrt(np.sum(v * v, axis=-1))


def sd_sphere(p, c, r):
    return length(p - np.asarray(c)) - r


def sd_ellipsoid(p, c, r):
    q = (p - np.asarray(c)) / np.asarray(r)
    k0 = length(q)
    k1 = length(q / np.asarray(r))
    return k0 * (k0 - 1.0) / np.maximum(k1, 1e-6)


def sd_round_cone(p, a, b, r1, r2):
    """Rounded cone between points a (radius r1) and b (radius r2) (Inigo Quilez)."""
    a = np.asarray(a, dtype=np.float64)
    b = np.asarray(b, dtype=np.float64)
    ba = b - a
    l2 = float(np.dot(ba, ba))
    rr = r1 - r2
    a2 = l2 - rr * rr
    il2 = 1.0 / l2
    pa = p - a
    y = np.sum(pa * ba, axis=-1)
    z = y - l2
    xv = pa * l2 - y[..., None] * ba
    x2 = np.sum(xv * xv, axis=-1)
    y2 = y * y * l2
    z2 = z * z * l2
    k = np.sign(rr) * rr * rr * x2
    out = (np.sqrt(x2 * a2 * il2) + y * rr) * il2 - r1
    out = np.where(np.sign(z) * a2 * z2 > k, np.sqrt(x2 + z2) * il2 - r2, out)
    out = np.where(np.sign(y) * a2 * y2 < k, np.sqrt(x2 + y2) * il2 - r1, out)
    return out


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return b * (1 - h) + a * h - k * h * (1 - h)


def _rot(v, deg, pivot, i, j):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    q = np.array(v, dtype=np.float64) - pivot
    out = q.copy()
    out[..., i] = q[..., i] * c - q[..., j] * s
    out[..., j] = q[..., i] * s + q[..., j] * c
    return out + pivot


def rot_x(v, deg, pivot):
    return _rot(v, deg, pivot, 1, 2)


def rot_y(v, deg, pivot):
    return _rot(v, deg, pivot, 2, 0)


def rot_z(v, deg, pivot):
    return _rot(v, deg, pivot, 0, 1)


def _hash(i, j, k):
    v = np.sin(i * 127.1 + j * 311.7 + k * 74.7) * 43758.5453
    return v - np.floor(v)


def value_noise(p):
    """Trilinear value noise in [0, 1]."""
    fl = np.floor(p)
    f = p - fl
    f = f * f * (3 - 2 * f)
    i, j, k = fl[..., 0], fl[..., 1], fl[..., 2]
    fx, fy, fz = f[..., 0], f[..., 1], f[..., 2]
    out = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (fx if dx else 1 - fx) * (fy if dy else 1 - fy) * (fz if dz else 1 - fz)
                out = out + w * _hash(i + dx, j + dy, k + dz)
    return out


def fbm(p):
    return 0.62 * value_noise(p) + 0.38 * value_noise(p * 2.31 + 17.0)


def fur_streaks(p):
    """Fur strands: noise stretched along the hair (mostly downward)."""
    return fbm(p * np.array([46.0, 11.0, 46.0]))


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def mix(col, c, w):
    return col * (1 - w[..., None]) + np.asarray(c) * w[..., None]


# ---------------------------------------------------------------- look

FUR, EAR_IN, EYE, NOSE, TAIL, TEAR, WHISKER = range(7)

FUR_C = np.array([0.98, 0.80, 0.58])        # warm cream-ginger
STRIPE_C = np.array([0.86, 0.48, 0.20])     # tabby stripes
STRIPE_DK = np.array([0.72, 0.36, 0.14])
WHITE_C = np.array([0.99, 0.96, 0.91])
EAR_IN_C = np.array([0.98, 0.70, 0.70])
IRIS_OUT = np.array([0.30, 0.42, 0.10])
IRIS_IN = np.array([0.86, 0.80, 0.30])      # amber-green cat eyes
PUPIL_C = np.array([0.03, 0.03, 0.04])
INK_C = np.array([0.22, 0.12, 0.10])
MOUTH_C = np.array([0.48, 0.15, 0.20])
TONGUE_C = np.array([0.98, 0.52, 0.58])
NOSE_C = np.array([0.90, 0.50, 0.55])
BLUSH_C = np.array([1.00, 0.52, 0.58])
TEAR_C = np.array([0.55, 0.85, 1.00])
WHISKER_C = np.array([0.97, 0.96, 0.94])

EYE_C = ((-0.15, 0.40), (0.15, 0.40))
EYE_R = (0.085, 0.092)
EYE_Z = 0.425
MOUTH_Y = 0.255
GROUND = -0.86
NECK = np.array([0.0, 0.12, 0.04])
FUZZ = 0.022          # width of the soft fur halo (model units)


class Pose:
    """Everything that changes between frames.

    eyes:  open | happy (^ ^) | closed | half | wide (surprised) | dizzy | sad (droopy lids)
    mouth: w | smile | o | frown | wavy | none
    ears:  up | perk | droop | curious (right ear folded) | back (flattened)
    tail: swish along the ground (deg); puff: bristled tail
    crouch: 0 sitting .. 1 lying loaf; paw: 0..1 raises the left front paw
    head_yaw / tilt / pitch: head turn, tilt and nod (deg); breath: -1..1 chest rise
    ear_flick: -1..1 flicks the left (<0) or right (>0) ear back; groom: 0..1 brings the left paw
    to the mouth; yawn: 0..1 opens the mouth wide (mouths "lick" and "yawn")
    """

    def __init__(self, eyes="open", mouth="none", ears="up", tail=0.0, puff=False, blush=0.0, tear=False,
                 tilt=0.0, head_yaw=0.0, pitch=0.0, crouch=0.0, paw=0.0, breath=0.0, ear_flick=0.0,
                 groom=0.0, yawn=0.0):
        self.ear_flick, self.groom, self.yawn = ear_flick, groom, yawn
        self.eyes, self.mouth, self.ears = eyes, mouth, ears
        self.tail, self.puff, self.blush, self.tear = tail, puff, blush, tear
        self.tilt, self.head_yaw, self.pitch = tilt, head_yaw, pitch
        self.crouch, self.paw, self.breath = crouch, paw, breath


POSE = Pose()

# Tail: from under the rump, round the right side, tip resting in front of the paws
_TAIL_REST = [(0.04, -0.80, -0.36), (0.24, -0.82, -0.40), (0.48, -0.82, -0.22), (0.54, -0.81, 0.04),
              (0.44, -0.80, 0.26), (0.26, -0.78, 0.36)]
_TAIL = {}


def _catmull(p0, p1, p2, p3, t):
    return tuple(0.5 * ((2 * b) + (-a + c) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (-a + 3 * b - 3 * c + d) * t ** 3)
                 for a, b, c, d in zip(p0, p1, p2, p3))


def set_pose(pose):
    """Make pose current and precompute the tail curve for it."""
    global POSE
    POSE = pose
    base = np.array(_TAIL_REST[0])
    ctrl = []
    for i, c in enumerate(_TAIL_REST):
        q = rot_y(np.array(c), pose.tail * (i / (len(_TAIL_REST) - 1)) ** 1.5, base)   # tip swishes most
        if i >= len(_TAIL_REST) - 2:
            q[1] += 0.03 * abs(pose.tail) / 10        # tip lifts a little as it flicks
        ctrl.append(tuple(q))
    c = [ctrl[0]] + ctrl + [ctrl[-1]]
    pts = []
    for i in range(1, len(c) - 2):
        for k in range(5):
            pts.append(np.array(_catmull(c[i - 1], c[i], c[i + 1], c[i + 2], k / 5)))
    pts.append(np.array(ctrl[-1]))
    _TAIL["pts"] = pts
    _TAIL["base"] = np.array(ctrl[0])


set_pose(POSE)


def upper_space(p):
    """Chest/head coordinates: undo the crouch (the hips stay on the ground)."""
    return p + np.array([0.0, 0.24 * POSE.crouch, -0.06 * POSE.crouch])


def head_space(p):
    """Head coordinates: undo crouch, turn, nod and tilt so the head is modelled upright."""
    q = upper_space(p)
    q = rot_y(q, -POSE.head_yaw, NECK)
    q = rot_x(q, -POSE.pitch, NECK)
    return rot_z(q, -POSE.tilt, NECK)


def ear_tips():
    tips = {"up": ((-0.34, 0.95, 0.00), (0.34, 0.95, 0.00)), "perk": ((-0.30, 1.00, 0.04), (0.30, 1.00, 0.04)),
            "droop": ((-0.52, 0.74, -0.02), (0.52, 0.74, -0.02)), "back": ((-0.46, 0.80, -0.16), (0.46, 0.80, -0.16)),
            "curious": ((-0.34, 0.96, 0.00), (0.50, 0.76, -0.02))}[POSE.ears]
    tips = [np.array(t, dtype=np.float64) for t in tips]
    back = (np.array([-0.46, 0.82, -0.18]), np.array([0.46, 0.82, -0.18]))
    side = 0 if POSE.ear_flick < 0 else 1
    k = abs(POSE.ear_flick)
    tips[side] = tips[side] * (1 - k) + back[side] * k
    return tuple(tuple(t) for t in tips)


def scene(p, want_mat=False):
    """Distance (and material ids when want_mat) for points p (..., 3). The cat faces +z."""
    h = head_space(p)
    u = upper_space(p)
    br = 1.0 + 0.025 * POSE.breath

    # Head: rounder skull, cheek ruffs, a defined muzzle and chin
    d_head = sd_ellipsoid(h, (0, 0.38, 0.08), (0.40, 0.34, 0.36))
    cheeks = np.minimum(sd_ellipsoid(h, (-0.22, 0.26, 0.16), (0.20, 0.15, 0.18)),
                        sd_ellipsoid(h, (0.22, 0.26, 0.16), (0.20, 0.15, 0.18)))
    muzzle = np.minimum(sd_sphere(h, (-0.055, 0.255, 0.40), 0.068), sd_sphere(h, (0.055, 0.255, 0.40), 0.068))
    muzzle = smin(muzzle, sd_sphere(h, (0, 0.20, 0.37), 0.055), 0.03)
    brow = np.minimum(sd_sphere(h, (-0.15, 0.47, 0.30), 0.10), sd_sphere(h, (0.15, 0.47, 0.30), 0.10))
    head = smin(smin(smin(d_head, cheeks, 0.10), muzzle, 0.05), brow, 0.08)

    tl, tr = ear_tips()
    ears = np.minimum(sd_round_cone(h, (-0.22, 0.60, 0.04), tl, 0.15, 0.022),
                      sd_round_cone(h, (0.22, 0.60, 0.04), tr, 0.15, 0.022))
    head = smin(head, ears, 0.04)

    # Body: upright chest over wide hips; breathing swells the chest
    chest = sd_ellipsoid(u, (0, -0.24, 0.02), (0.30 * br, 0.40, 0.30 * br))
    hips = sd_ellipsoid(p, (0, -0.58, -0.14), (0.40, 0.30, 0.38))
    thighs = np.minimum(sd_ellipsoid(p, (-0.27, -0.60, -0.06), (0.16, 0.24, 0.26)),
                        sd_ellipsoid(p, (0.27, -0.60, -0.06), (0.16, 0.24, 0.26)))
    body = smin(smin(chest, hips, 0.16), thighs, 0.08)

    dy = 0.24 * POSE.crouch
    legs = None
    for sx in (-1, 1):
        top = (sx * 0.12, -0.30 - dy, 0.14)
        foot = np.array([sx * 0.12, GROUND + 0.04, 0.24])
        if sx < 0 and POSE.paw > 0:
            foot = foot * (1 - POSE.paw) + np.array([-0.20, -0.34 - dy, 0.42]) * POSE.paw
        if sx < 0 and POSE.groom > 0:
            foot = foot * (1 - POSE.groom) + np.array([-0.06, 0.12, 0.40]) * POSE.groom
        leg = sd_round_cone(p, top, tuple(foot), 0.078, 0.064)
        paw = sd_ellipsoid(p, tuple(foot + np.array([0, -0.015, 0.04])), (0.075, 0.045, 0.09))
        bpaw = sd_ellipsoid(p, (sx * 0.29, GROUND + 0.02, 0.16), (0.075, 0.045, 0.12))
        part = np.minimum(smin(leg, paw, 0.04), bpaw)
        legs = part if legs is None else np.minimum(legs, part)
    body = smin(body, legs, 0.05)

    fur = smin(head, body, 0.10)

    far = np.full(fur.shape, 9.0)
    if POSE.eyes in ("open", "wide", "sad", "half"):
        k = 1.12 if POSE.eyes == "wide" else 1.0
        eyes = np.minimum(sd_ellipsoid(h, (EYE_C[0][0], EYE_C[0][1], EYE_Z), (EYE_R[0] * k, EYE_R[1] * k, 0.05)),
                          sd_ellipsoid(h, (EYE_C[1][0], EYE_C[1][1], EYE_Z), (EYE_R[0] * k, EYE_R[1] * k, 0.05)))
    else:
        eyes = far
    nose = sd_ellipsoid(h, (0, 0.305, 0.462), (0.038, 0.024, 0.024))

    tail = None
    pts = _TAIL["pts"]
    for i, c in enumerate(pts):
        r = (0.075 - 0.02 * i / (len(pts) - 1)) * (1.45 if POSE.puff else 1.0)
        s = sd_sphere(p, c, r)
        tail = s if tail is None else smin(tail, s, 0.07)

    whisk = None
    for sx in (-1, 1):
        for o in (-0.025, 0.0, 0.025):
            w = sd_round_cone(h, (sx * 0.09, 0.25 + o, 0.43), (sx * 0.52, 0.27 + 2.2 * o, 0.30), 0.008, 0.004)
            whisk = w if whisk is None else np.minimum(whisk, w)
    tear = sd_ellipsoid(h, (-0.14, 0.29, 0.445), (0.022, 0.034, 0.022)) if POSE.tear else far

    ds = [fur, eyes, nose, tail, tear, whisk]
    d = ds[0]
    for x in ds[1:]:
        d = np.minimum(d, x)
    if not want_mat:
        return d
    ids = [FUR, EYE, NOSE, TAIL, TEAR, WHISKER]
    mat = np.full(d.shape, FUR, dtype=np.int8)
    best = ds[0].copy()
    for x, mid in zip(ds[1:], ids[1:]):
        closer = x < best
        mat[closer] = mid
        best = np.minimum(best, x)
    inner = np.minimum(
        sd_round_cone(h, (-0.21, 0.63, 0.10), (tl[0] * 0.94, tl[1] - 0.05, tl[2] + 0.05), 0.09, 0.012),
        sd_round_cone(h, (0.21, 0.63, 0.10), (tr[0] * 0.94, tr[1] - 0.05, tr[2] + 0.05), 0.09, 0.012))
    ear_front = (mat == FUR) & (ears < 0.015) & (inner < 0.025) & (h[..., 2] > 0.03) & (h[..., 1] > 0.62)
    mat[ear_front] = EAR_IN
    return d, mat


def normal(p):
    e = 1.5e-3
    n = np.stack([scene(p + v) - scene(p - v) for v in (np.array([e, 0, 0]), np.array([0, e, 0]), np.array([0, 0, e]))],
                 axis=-1)
    return n / np.maximum(length(n)[..., None], 1e-9)


# ---------------------------------------------------------------- colour


def _arc(x, y, cx, cy, r, w, upper):
    dx, dy = x - cx, y - cy
    ring = np.abs(np.sqrt(dx * dx + (dy * 0.95) ** 2) - r) < w
    return ring & ((dy > -0.004) if upper else (dy < 0.004))


def eye_color(h, eye, col):
    x, y = h[..., 0], h[..., 1]
    k = 1.12 if POSE.eyes == "wide" else 1.0
    rx, ry = EYE_R[0] * k, EYE_R[1] * k
    for side, (cx, cy) in zip((-1, 1), EYE_C):
        ex, ey = (x - cx) / rx, (y - cy) / ry
        r = np.sqrt(ex * ex + ey * ey)
        here = eye & (np.abs(x - cx) < 0.15)
        t = np.clip(r, 0, 1)[..., None]
        c = IRIS_IN * (1 - t ** 1.8) + IRIS_OUT * t ** 1.8
        streak = 0.92 + 0.08 * np.sin(np.arctan2(ey, ex) * 18)[..., None]     # iris fibres
        c = c * streak * (0.70 + 0.30 * np.clip(-ey + 0.5, 0, 1))[..., None]   # shade under the lid
        col[here] = c[here]
        if POSE.eyes == "wide":
            pupil = (ex / 0.30) ** 2 + (ey / 0.36) ** 2 < 1        # startled: small round pupil
        else:
            pupil = (ex / 0.30) ** 2 + (ey / 0.86) ** 2 < 1        # relaxed: tall oval pupil
        col[here & pupil] = PUPIL_C
        col[here & (r > 0.92)] = PUPIL_C * 3                       # dark rim
        g1 = ((x - (cx - 0.028)) ** 2 + (y - (cy + 0.035)) ** 2) < 0.022 ** 2
        g2 = ((x - (cx + 0.025)) ** 2 + (y - (cy - 0.035)) ** 2) < 0.010 ** 2
        col[here & g1] = 1.0
        col[here & g2] = 0.92
        uu = (x - cx) * -side   # >0 toward the nose
        if POSE.eyes == "half":
            col[here & (y > cy - 0.005)] = FUR_C
            col[here & (np.abs(y - cy + 0.005) < 0.010)] = INK_C
        elif POSE.eyes == "sad":
            line = cy + 0.035 + 0.45 * uu
            col[here & (y > line)] = FUR_C
            col[here & (np.abs(y - line) < 0.010)] = INK_C


def face_decals(h, mat, col):
    x, y, z = h[..., 0], h[..., 1], h[..., 2]
    face = (mat == FUR) & (z > 0.25)
    for side, (cx, cy) in zip((-1, 1), EYE_C):
        if POSE.eyes == "happy":
            col[face & _arc(x, y, cx, cy - 0.035, 0.07, 0.014, True)] = INK_C
        elif POSE.eyes == "closed":
            col[face & _arc(x, y, cx, cy + 0.02, 0.07, 0.012, False)] = INK_C
        elif POSE.eyes == "dizzy":
            dx, dy = x - cx, y - cy
            r = np.sqrt(dx * dx + dy * dy)
            ang = np.arctan2(dy, dx * side) / (2 * math.pi)
            col[face & (np.mod(r / 0.032 - ang, 1.0) < 0.38) & (r < 0.09)] = INK_C

    m = (mat == FUR) & (z > 0.33)
    my = MOUTH_Y
    # Philtrum line from nose down to the mouth
    col[m & (np.abs(x) < 0.005) & (y < 0.29) & (y > my)] = INK_C * 1.5
    if POSE.mouth in ("w", "none"):
        col[m & (_arc(x, y, -0.026, my, 0.026, 0.007, False) | _arc(x, y, 0.026, my, 0.026, 0.007, False))] = INK_C
    elif POSE.mouth == "lick":
        col[m & (_arc(x, y, -0.026, my, 0.026, 0.007, False) | _arc(x, y, 0.026, my, 0.026, 0.007, False))] = INK_C
        col[m & (((x / 0.022) ** 2 + ((y - my + 0.028) / 0.022) ** 2) < 1)] = TONGUE_C
    elif POSE.mouth == "yawn":
        k = POSE.yawn
        cy = my - 0.055 * k
        inside = ((x / (0.03 + 0.03 * k)) ** 2 + ((y - cy) / (0.02 + 0.06 * k)) ** 2) < 1
        col[m & inside] = MOUTH_C
        col[m & inside & (((x / (0.02 + 0.02 * k)) ** 2 + ((y - cy + 0.045 * k) / (0.03 * k + 0.005)) ** 2) < 1)] = TONGUE_C
        top = cy + 0.02 + 0.06 * k
        for fx in (-0.022 - 0.012 * k, 0.022 + 0.012 * k):
            col[m & inside & (((x - fx) ** 2 + (y - top + 0.016) ** 2) < 0.009 ** 2)] = WHITE_C
    elif POSE.mouth == "smile":
        inside = (y < my) & (((x / 0.07) ** 2 + ((y - my) / 0.062) ** 2) < 1)
        col[m & inside] = MOUTH_C
        col[m & inside & (((x / 0.04) ** 2 + ((y - my + 0.048) / 0.022) ** 2) < 1)] = TONGUE_C
    elif POSE.mouth == "o":
        col[m & (((x / 0.024) ** 2 + ((y - my + 0.03) / 0.03) ** 2) < 1)] = MOUTH_C
    elif POSE.mouth == "frown":
        col[m & _arc(x, y, 0.0, my - 0.05, 0.036, 0.008, True)] = INK_C
    elif POSE.mouth == "wavy":
        col[m & (np.abs(y - (my - 0.02 + 0.010 * np.sin(x * 95))) < 0.007) & (np.abs(x) < 0.06)] = INK_C


def base_color(p, mat):
    h = head_space(p)
    u = upper_space(p)
    col = np.zeros(p.shape)
    col[:] = FUR_C
    fur = (mat == FUR).astype(np.float64)
    st = fur_streaks(p)
    blot = fbm(p * 4.0)

    # Fur colour variation: strands, larger blotches, darker along the back
    col *= (0.86 + 0.24 * st)[..., None] * (0.94 + 0.10 * blot)[..., None]
    col *= (1.0 - 0.12 * smooth(-0.1, -0.4, p[..., 2]) * smooth(-0.5, 0.2, p[..., 1]))[..., None]

    # Tabby: soft "M" lines on the forehead
    ax = np.abs(h[..., 0])
    hy = h[..., 1]
    lines = np.minimum(np.minimum(ax, np.abs(ax - 0.075) + 0.004), np.abs(ax - 0.15) + 0.008)
    m_w = smooth(0.020, 0.008, lines) * smooth(0.50, 0.58, hy) * smooth(-0.05, 0.05, h[..., 2])
    m_w *= smooth(0.47, 0.42, length(h - np.array([0, 0.38, 0.08])) - 0.0)
    col = mix(col, STRIPE_C * (0.9 + 0.2 * st)[..., None], fur * m_w * 0.8)
    # Wavy bands on the flanks, hips and tail side
    band = np.sin(p[..., 1] * 21 + np.abs(p[..., 0]) * 7 + blot * 3.2)
    flank = smooth(0.12, 0.24, np.abs(p[..., 0])) * smooth(0.15, 0.0, hy) * smooth(0.30, 0.10, p[..., 2])
    col = mix(col, STRIPE_C * (0.9 + 0.2 * st)[..., None], fur * flank * smooth(0.35, 0.8, band) * 0.75)
    # Faint rings on the front legs
    legw = smooth(0.10, 0.18, p[..., 2]) * smooth(-0.40, -0.48, p[..., 1]) * smooth(0.22, 0.17, np.abs(p[..., 0]))
    col = mix(col, STRIPE_C, fur * legw * smooth(0.6, 0.9, np.sin(p[..., 1] * 38 + blot * 2)) * 0.5)

    # White bib, muzzle, chin and paws (soft edges)
    e = np.sqrt((u[..., 0] / 0.17) ** 2 + ((u[..., 1] + 0.18) / 0.34) ** 2)
    bib = smooth(1.0, 0.75, e + 0.15 * (blot - 0.5)) * smooth(0.06, 0.18, u[..., 2])
    muz = np.minimum(length(h - np.array([-0.055, 0.255, 0.40])), length(h - np.array([0.055, 0.255, 0.40])))
    muzzle = np.maximum(smooth(0.095, 0.072, muz), smooth(0.075, 0.055, length(h - np.array([0, 0.20, 0.37]))))
    paws = smooth(GROUND + 0.12, GROUND + 0.07, p[..., 1])
    white = np.clip(np.maximum(np.maximum(bib, muzzle), paws), 0, 1) * fur
    col = mix(col, WHITE_C * (0.93 + 0.08 * st)[..., None], white)

    # Blush
    k = 0.15 + 0.55 * POSE.blush
    rad = 0.06 + 0.025 * POSE.blush
    for cx in (-0.23, 0.23):
        dd = np.sqrt((h[..., 0] - cx) ** 2 + ((h[..., 1] - 0.27) * 1.6) ** 2)
        col = mix(col, BLUSH_C, fur * smooth(rad, rad * 0.5, dd) * smooth(0.15, 0.25, h[..., 2]) * k)

    n = st * 2 - 1
    col[mat == EAR_IN] = EAR_IN_C * (0.92 + 0.08 * n[mat == EAR_IN])[..., None]
    eye_color(h, mat == EYE, col)
    col[mat == NOSE] = NOSE_C
    col[mat == TEAR] = TEAR_C
    col[mat == WHISKER] = WHISKER_C

    # Tail: rings, darker tip
    tl = length(p - _TAIL["base"])
    ring = smooth(0.0, 0.6, np.sin(tl * 24 + blot * 2)) * 0.8
    tc = mix(np.broadcast_to(FUR_C, p.shape) * 0.95, STRIPE_DK, np.maximum(ring, smooth(0.72, 0.86, tl)))
    tc = tc * (0.86 + 0.24 * st)[..., None]
    col[mat == TAIL] = tc[mat == TAIL]

    face_decals(h, mat, col)
    return col


# ---------------------------------------------------------------- render

CAM_TILT = 7.0


def soft_shadow(p, light):
    res = np.ones(len(p))
    t = np.full(len(p), 0.03)
    for _ in range(20):
        d = scene(p + light * t[:, None])
        res = np.minimum(res, 7.0 * d / t)
        t += np.clip(d, 0.015, 0.15)
    return np.clip(res, 0, 1)


def shade(pm, rd):
    """Colour for surface points pm (model space == world space; the camera does not turn)."""
    _, mat = scene(pm, want_mat=True)
    nm = normal(pm)
    # Fur bump: tilt normals by the strand-noise gradient
    e = 0.006
    s0 = fur_streaks(pm)
    g = np.stack([fur_streaks(pm + np.array([e, 0, 0])) - s0, fur_streaks(pm + np.array([0, e, 0])) - s0,
                  fur_streaks(pm + np.array([0, 0, e])) - s0], axis=-1) / e
    g -= (g * nm).sum(-1, keepdims=True) * nm
    furry = ((mat == FUR) | (mat == TAIL))[:, None]
    nm = np.where(furry, nm - 0.012 * g, nm)
    nm /= np.maximum(length(nm)[..., None], 1e-9)
    col = base_color(pm, mat)

    key = np.array([-0.50, 0.72, 0.55])
    key /= np.linalg.norm(key)
    fill = np.array([0.80, 0.10, 0.40])
    fill /= np.linalg.norm(fill)

    wrap = np.clip((nm @ key + 0.40) / 1.40, 0, 1)            # soft wrap: fur scatters light
    sh = 0.35 + 0.65 * soft_shadow(pm + nm * 0.012, key)
    fil = np.clip(nm @ fill, 0, 1)
    sky = 0.5 + 0.5 * nm[:, 1]
    ao = np.ones(len(pm))
    for k in (0.03, 0.08, 0.16):
        ao -= np.clip(k - scene(pm + nm * k), 0, 1) * 1.8
    ao = np.clip(ao, 0.40, 1)
    rim = np.clip(1 - np.abs(nm @ -rd), 0, 1) ** 2.5

    light = (np.array([1.00, 0.94, 0.84]) * (wrap * sh)[:, None] * 0.92
             + np.array([0.55, 0.62, 0.80]) * fil[:, None] * 0.24
             + np.array([0.46, 0.46, 0.52]) * (sky * ao)[:, None] * 0.62)
    out = col * light + rim[:, None] * np.array([1.0, 0.90, 0.78]) * 0.30 * (0.5 + 0.5 * sh)[:, None]

    hv = key - rd
    hv /= np.linalg.norm(hv)
    spec = np.clip(nm @ hv, 0, 1)
    wet = (mat == EYE) | (mat == NOSE) | (mat == TEAR)
    out[wet] += (spec[wet] ** 70)[:, None] * 0.9 * sh[wet][:, None]
    wh = mat == WHISKER
    out[wh] = WHISKER_C * (0.75 + 0.25 * sky[wh])[:, None]
    return np.clip(out, 0, 1) ** (1 / 1.08), mat


def render(out_w, out_h):
    ss = 2
    nw, nh = out_w * ss, out_h * ss
    span_y = 2.02
    span_x = span_y * out_w / out_h
    xs = (np.arange(nw) + 0.5) / nw * span_x - span_x / 2 + 0.03
    ys = span_y / 2 - (np.arange(nh) + 0.5) / nh * span_y + 0.07
    X, Y = np.meshgrid(xs, ys)
    tilt = math.radians(CAM_TILT)
    ro = np.stack([X, Y * math.cos(tilt) + 3 * math.sin(tilt), -Y * math.sin(tilt) + 3 * math.cos(tilt)], axis=-1)
    ro = ro.reshape(-1, 3)
    rd = np.array([0, -math.sin(tilt), -math.cos(tilt)])

    n_px = ro.shape[0]
    t = np.zeros(n_px)
    hit = np.zeros(n_px, dtype=bool)
    min_d = np.full(n_px, 9.0)
    t_min = np.zeros(n_px)
    act = np.arange(n_px)
    for _ in range(170):
        if act.size == 0:
            break
        d = scene(ro[act] + rd * t[act, None])
        closer = d < min_d[act]
        min_d[act[closer]] = d[closer]
        t_min[act[closer]] = t[act[closer]]
        t[act] += d * 0.85
        h = d < 4e-4
        hit[act[h]] = True
        act = act[~h & (t[act] < 7)]

    rgba = np.zeros((n_px, 4))
    if hit.any():
        c, _ = shade(ro[hit] + rd * t[hit, None], rd)
        rgba[hit, :3] = c
        rgba[hit, 3] = 1.0

    # Fluffy outline: near misses become translucent, strand-broken fur
    fz = ~hit & (min_d < FUZZ)
    if fz.any():
        pf = ro[fz] + rd * t_min[fz, None]
        c, mat = shade(pf, rd)
        strands = smooth(0.25, 0.75, fbm(pf * np.array([120.0, 30.0, 120.0])))
        a = np.clip(1 - min_d[fz] / FUZZ, 0, 1) ** 1.4 * strands
        a[(mat != FUR) & (mat != TAIL) & (mat != EAR_IN)] = 0
        rgba[fz, :3] = c
        rgba[fz, 3] = np.clip(a, 0, 1)

    img = Image.fromarray((rgba.reshape(nh, nw, 4) * 255 + 0.5).astype(np.uint8), "RGBA")
    return img.resize((out_w, out_h), Image.LANCZOS)


# ---------------------------------------------------------------- animation set


def cycle(n, fn):
    """n poses sampled around one full cycle (phase 0..2pi), so the loop wraps seamlessly."""
    return [fn(2 * math.pi * i / n) for i in range(n)]


S, C = math.sin, math.cos

# Group name -> list of Pose kwargs. The firmware loops each mood group; BLINK and GLANCE are
# one-shot overlays played from the idle pose.
ANIMS = [
    ("IDLE", cycle(8, lambda a: dict(tail=12 * S(a), breath=S(a * 2)))),
    ("BLINK", [dict(eyes="half"), dict(eyes="closed")]),
    ("GLANCE", [dict(head_yaw=-16, tilt=-2), dict(head_yaw=-8, tilt=-1), dict(head_yaw=8, tilt=1),
                dict(head_yaw=16, tilt=2)]),
    ("HAPPY", cycle(6, lambda a: dict(eyes="happy", mouth="smile", ears="perk", blush=0.6, tail=18 * S(a),
                                      paw=0.6 + 0.4 * S(a), tilt=4 * S(a)))),
    ("LOVE", cycle(6, lambda a: dict(eyes="happy", mouth="w", blush=1.0, tilt=9 * S(a), pitch=-3,
                                     tail=8 * S(a), breath=S(a)))),
    ("CURIOUS", cycle(4, lambda a: dict(mouth="o", ears="curious", tilt=12 + 3 * S(a), head_yaw=8,
                                        tail=10 * S(a)))),
    ("SURPRISED", cycle(4, lambda a: dict(eyes="wide", mouth="o", ears="perk", puff=True, tail=4 * S(a),
                                          tilt=1.5 * S(a * 2), pitch=-4))),
    ("DIZZY", cycle(6, lambda a: dict(eyes="dizzy", mouth="wavy", ears="curious", tilt=10 * S(a),
                                      head_yaw=7 * C(a), tail=10 * S(a)))),
    ("SLEEPY", cycle(6, lambda a: dict(eyes="closed", ears="droop", crouch=1.0, pitch=10, tilt=-6,
                                       breath=S(a), tail=3 * S(a)))),
    ("SAD", cycle(4, lambda a: dict(eyes="sad", mouth="frown", ears="back", crouch=0.35, pitch=8,
                                    tear=True, breath=S(a), tilt=-2 + S(a)))),
    # Spontaneous one-shot actions, mixed in at random by the firmware
    ("EARFLICK", [dict(ear_flick=0.6), dict(ear_flick=1.0), dict(ear_flick=-0.6), dict(ear_flick=-1.0)]),
    ("LOOKUP", [dict(pitch=-6, ears="perk"), dict(pitch=-14, ears="perk", head_yaw=4),
                dict(pitch=-14, ears="perk", head_yaw=10, tilt=4)]),
    ("GROOM", [dict(groom=0.5, eyes="half", pitch=4), dict(groom=1.0, eyes="closed", mouth="lick", pitch=8),
               dict(groom=1.0, eyes="closed", mouth="lick", pitch=12, tilt=-5),
               dict(groom=0.9, eyes="closed", pitch=7, tilt=4)]),
    ("YAWN", [dict(yawn=0.35, mouth="yawn", eyes="half", pitch=-4),
              dict(yawn=0.75, mouth="yawn", eyes="closed", ears="back", pitch=-8),
              dict(yawn=1.0, mouth="yawn", eyes="closed", ears="back", pitch=-10),
              dict(yawn=0.5, mouth="yawn", eyes="half", pitch=-5)]),
    ("FLICK", [dict(tail=22), dict(tail=34, breath=0.5), dict(tail=18), dict(tail=-8)]),
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out_dir")
    ap.add_argument("--width", type=int, default=200)
    ap.add_argument("--height", type=int, default=240)
    ap.add_argument("--header", help="write a C header with the frame groups here")
    ap.add_argument("--only", help="render only these groups (comma separated, for previews)")
    ap.add_argument("--first", action="store_true", help="only the first frame of each group (preview)")
    args = ap.parse_args()
    os.makedirs(args.out_dir, exist_ok=True)

    frames, groups, idx = [], [], 0
    for name, seq in ANIMS:
        if args.first:
            seq = seq[:1]
        groups.append((name, idx, len(seq)))
        if args.only and name not in args.only.split(","):
            idx += len(seq)      # keep numbering stable: frames of skipped groups already exist
            continue
        for kw in seq:
            set_pose(Pose(**kw))
            img = render(args.width, args.height)
            img.save(os.path.join(args.out_dir, f"neko3d_{idx:02d}.png"))
            frames.append(img)
            idx += 1
            print(f"{name} frame {idx}", flush=True)

    if args.header:
        with open(args.header, "w", encoding="ascii", newline="\n") as f:
            f.write("/* Generated by tools/render3d/neko3d.py: do not edit. */\n#pragma once\n\n")
            f.write(f"#define NEKO3D_FRAMES {idx}\n")
            for name, start, cnt in groups:
                f.write(f"#define NEKO3D_{name}_START {start}\n#define NEKO3D_{name}_COUNT {cnt}\n")

    cols = 8
    rows = math.ceil(len(frames) / cols)
    sheet = Image.new("RGBA", (cols * args.width, rows * args.height), (16, 20, 28, 255))
    for i, f in enumerate(frames):
        sheet.alpha_composite(f, ((i % cols) * args.width, (i // cols) * args.height))
    sheet.save(os.path.join(args.out_dir, "contact_sheet.png"))


if __name__ == "__main__":
    main()
