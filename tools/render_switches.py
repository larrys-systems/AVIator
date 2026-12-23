# Renders the controls of the start panel into AVIator/images: a small ray marcher with chrome, red plastic, soft shadows.
#   python render_switches.py [folder]      needs Pillow and numpy. About a minute.
# Sizes have to match hud.h's kImages, 1 = one pixel of a window 1080 high; three files each, as in make_images.py.
# x right, y up, z out of the panel towards you. Everything is drawn once, large, and then made smaller.
import os
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "images")
BIG = 8  # pixels per unit while rendering
FAR = 230.0  # of the eye
CHROME, STEEL, RED, BLACK, WHITE, DARK, PANEL = range(7)


def norm(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


LIGHT = norm(np.array([-0.42, 0.62, 0.78]))


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# ---- shapes: distance to the surface ----
def cylinder(p, r, z0, z1, edge=0.4):
    d = np.stack([np.hypot(p[:, 0], p[:, 1]) - r + edge, np.abs(p[:, 2] - (z0 + z1) / 2) - (z1 - z0) / 2 + edge], -1)
    return np.minimum(d.max(-1), 0) + np.linalg.norm(np.maximum(d, 0), axis=-1) - edge


def box(p, half, edge):
    q = np.abs(p) - np.array(half) + edge
    return np.minimum(q.max(-1), 0) + np.linalg.norm(np.maximum(q, 0), axis=-1) - edge


def hexagon(p, r, z0, z1, turn=0.0):
    a = turn + np.pi / 3 * np.arange(3)
    side = np.abs(p[:, :1] * np.cos(a) + p[:, 1:2] * np.sin(a)).max(-1) - r
    cone = (np.hypot(p[:, 0], p[:, 1]) - r * 1.08 + 0.9 * (p[:, 2] - z1)) * 0.74  # the turned chamfer of a nut
    return np.maximum(np.maximum(side, cone), np.abs(p[:, 2] - (z0 + z1) / 2) - (z1 - z0) / 2)


def bat(p, a, b, ra, rb):  # a rod that gets thicker towards its round end
    ab = b - a
    t = np.clip(((p - a) @ ab) / (ab @ ab), 0, 1)
    return (np.linalg.norm(p - a - t[:, None] * ab, axis=-1) - (ra + (rb - ra) * t**1.3)) * 0.9


def tilt(p, deg, at=(0, 0, 0)):  # turned about an axis along x
    c, s = np.cos(np.radians(deg)), np.sin(np.radians(deg))
    q = p - np.array(at)
    return np.stack([q[:, 0], c * q[:, 1] + s * q[:, 2], -s * q[:, 1] + c * q[:, 2]], -1)


def toggle(up, long=29.0, k=1.0):
    a = np.radians(37 if up else -37)
    tip = np.array([0, np.sin(a), np.cos(a)]) * long

    def scene(p):
        thread = 0.22 * np.cos(p[:, 2] * 2 * np.pi / 1.5)
        return [
            (cylinder(p, 14 * k, 0, 1.3), STEEL),
            (hexagon(p, 10.6 * k, 1.3, 6.2, 0.2), STEEL),
            (cylinder(p, 7 * k, 0, 10) + thread * (p[:, 2] < 9), STEEL),
            (np.linalg.norm(p - np.array([0, 0, 8.6]), axis=-1) - 4.9 * k, DARK),
            (bat(p, np.array([0, 0, 8.0]), np.array([0, 0, 8.0]) + tip, 2.3 * k, 4.7 * k), CHROME),
        ]

    return scene


def guarded(up):  # a red cover on a hinge: it has to be open before the switch can go up
    inner = toggle(up, 23, 0.82)

    def scene(p):
        hinge = np.array([0, 15.0, 5.0])
        q = tilt(p, -104 if up else 0, hinge)  # y from the hinge downwards, z up
        q = q - np.array([0, -16.5, 7.5])
        shell = np.maximum(box(q, (11.5, 17, 10.5), 3.2), -box(q - np.array([0, -2.5, -3.0]), (9.6, 16.6, 11), 2.4))
        shell = np.minimum(shell, box(q - np.array([0, -11, 10.6]), (6.5, 0.9, 0.9), 0.5))  # ribs for the finger
        shell = np.minimum(shell, box(q - np.array([0, -7.5, 10.6]), (6.5, 0.9, 0.9), 0.5))
        shell = np.minimum(shell, box(q - np.array([0, -4, 10.6]), (6.5, 0.9, 0.9), 0.5))
        pin = np.stack([p[:, 1] - hinge[1], p[:, 2] - hinge[2], p[:, 0]], -1)
        base = box(p - np.array([0, 0, 0.8]), (13, 20.5, 0.8), 0.7)
        parts = [(shell, RED), (cylinder(pin, 2.4, -13, 13), STEEL), (base, DARK)]
        return parts + (inner(p) if up else [])

    return scene


def knob(deg):  # 0 up, clockwise
    s, c = np.sin(np.radians(deg)), np.cos(np.radians(deg))

    def scene(p):
        a, r = np.arctan2(p[:, 0], p[:, 1]), np.hypot(p[:, 0], p[:, 1])
        grip = 1.7 * np.abs(np.cos(a * 11)) * smooth(2.5, 5, p[:, 2])
        body = cylinder(p, 21 - 0.06 * p[:, 2] * 1.0, 0.6, 16, 1.6)
        body = np.maximum(body, (r - 21.4 + 0.12 * p[:, 2] + grip) * 0.8)
        cap = np.maximum(body, -cylinder(p, 14.5, 15.2, 20, 0.3))
        along, side = p[:, 0] * s + p[:, 1] * c, np.abs(p[:, 0] * c - p[:, 1] * s)
        mark = np.maximum(np.maximum(side - 1.35, 5 - along), np.maximum(along - 19.2, body - 0.25))
        return [(cylinder(p, 24, 0, 0.9), STEEL), (cap, BLACK), (mark, WHITE)]

    return scene


def screw(p):
    turn = np.radians(28)
    q = np.stack([p[:, 0] * np.cos(turn) + p[:, 1] * np.sin(turn), p[:, 1] * np.cos(turn) - p[:, 0] * np.sin(turn)], -1)
    head = np.maximum(np.linalg.norm(p - np.array([0, 0, -6.5]), axis=-1) - 8.4, -p[:, 2])
    slot = np.maximum(np.minimum(np.abs(q[:, 0]), np.abs(q[:, 1])) - 0.5, np.abs(q).max(-1) - 2.6)
    return [(np.maximum(head, -np.maximum(slot, 0.5 - p[:, 2])), STEEL)]


# ---- light ----
def room(d, rough):  # what a mirror sees looking that way: a dim cockpit, a windscreen above, a side window
    x, y, z = d[:, 0], d[:, 1], d[:, 2]
    w = 0.05 + rough
    v = 0.10 + 0.30 * smooth(-0.2, 1, y) + 0.05 * z
    v = v + 1.25 * smooth(0.36 - w, 0.36 + w, y) * smooth(0.97 + w, 0.97 - w, y) * smooth(-0.85 - w, -0.85 + w, x) * smooth(
        0.45 + w, 0.45 - w, x
    )
    v = v + 0.55 * smooth(0.62 - w, 0.62 + w, x) * smooth(0.55 + w, 0.55 - w, np.abs(y))
    v = v + 0.16 * smooth(-0.35, -0.95, y)  # light from the panel below
    return v[:, None] * (
        np.array([0.93, 0.98, 1.06]) * smooth(-0.2, 0.5, y)[:, None]
        + np.array([1.05, 0.99, 0.92]) * (1 - smooth(-0.2, 0.5, y))[:, None]
    )


def render(scene, w, h):
    W, H = w * BIG, h * BIG
    x, y = np.meshgrid((np.arange(W) + 0.5) / BIG - w / 2, h / 2 - (np.arange(H) + 0.5) / BIG)
    eye = np.array([0, 0, FAR])
    ray = norm(np.stack([x.ravel(), y.ravel(), np.zeros(W * H)], -1) - eye)

    def dist(p):
        return np.min([d for d, _ in scene(p)], axis=0)

    t = np.full(W * H, FAR - 62.0)
    live = np.arange(W * H)
    for _ in range(110):  # to the surface, or to the panel behind it
        p = eye + ray[live] * t[live, None]
        d = np.minimum(dist(p), p[:, 2])
        t[live] += d * 0.85
        live = live[d > 0.004]
        if not len(live):
            break
    p = eye + ray * t[:, None]
    parts = scene(p)
    ds = np.stack([d for d, _ in parts], -1)
    what = np.array([m for _, m in parts])[ds.argmin(-1)]
    what[p[:, 2] < ds.min(-1)] = PANEL

    e = 0.03
    n = norm(np.stack([dist(p + e * a) - dist(p - e * a) for a in np.eye(3)], -1))
    n[what == PANEL] = (0, 0, 1)

    lit = np.ones(W * H)  # soft shadow
    s = np.full(W * H, 0.5)
    for _ in range(38):
        d = dist(p + n * 0.1 + LIGHT * s[:, None])
        lit = np.minimum(lit, np.clip(0.5 + 5.5 * d / s, 0, 1))
        s += np.clip(d, 0.35, 3)
    ao = np.ones(W * H)  # corners get less light from all around
    for step, k in ((1, 0.16), (2.5, 0.10), (5, 0.06), (9, 0.035)):
        ao -= k * np.clip(step - np.minimum(dist(p + n * step), (p[:, 2] + n[:, 2] * step)), 0, step) / step * 2
    ao = np.clip(ao, 0.12, 1)

    view = -ray
    mirror = 2 * (n * view).sum(-1, keepdims=True) * n - view
    facing = np.clip((n * view).sum(-1), 0, 1)
    day = np.clip(n @ LIGHT, 0, 1) * lit
    half = np.clip(n @ norm(LIGHT + np.array([0, 0, 1.0])), 0, 1)
    rgb = np.zeros((W * H, 3))
    looks = {  # colour, share of the mirror, its roughness, highlight, its sharpness
        CHROME: ((0.05, 0.05, 0.055), 0.95, 0.03, 0.9, 220),
        STEEL: ((0.09, 0.093, 0.097), 0.62, 0.14, 0.5, 60),
        RED: ((0.72, 0.035, 0.025), 0.07, 0.12, 0.45, 60),
        BLACK: ((0.012, 0.0125, 0.014), 0.035, 0.3, 0.10, 30),
        WHITE: ((0.92, 0.92, 0.88), 0.03, 0.4, 0.05, 20),
        DARK: ((0.018, 0.019, 0.021), 0.05, 0.35, 0.10, 25),
    }
    for m, (colour, share, rough, shine, sharp) in looks.items():
        i = what == m
        if not i.any():
            continue
        fresnel = share + (1 - share) * 0.7 * (1 - facing[i]) ** 5
        matte = np.array(colour) * (1.05 * day[i] + 0.42 * ao[i] * (0.65 + 0.35 * n[i, 1]))[:, None]
        see = room(mirror[i], rough) * (fresnel * (0.35 + 0.65 * ao[i]))[:, None]
        rgb[i] = matte + see + (shine * half[i] ** sharp * lit[i])[:, None]
    rgb = np.clip(rgb, 0, None)
    rgb = (rgb * (1 + rgb / 2.6)) / (1 + rgb)  # bright parts roll off
    rgb = np.clip(rgb * 1.18, 0, 1) ** (1 / 2.0)
    alpha = np.where(what == PANEL, 0.78 * (1 - (0.45 + 0.55 * lit) * (0.35 + 0.65 * ao)), 1)
    edge = np.minimum(w / 2 - np.abs(x), h / 2 - np.abs(y)).ravel()  # a shadow must not end in a straight line
    alpha = np.where(what == PANEL, alpha * smooth(0, 5, edge), alpha)
    return np.concatenate([rgb * alpha[:, None], alpha[:, None]], -1).reshape(H, W, 4)  # colours times alpha


# ---- flat things ----
def rounded(x, y, w, h, r):
    qx, qy = np.abs(x) - w / 2 + r, np.abs(y) - h / 2 + r
    return np.minimum(np.maximum(qx, qy), 0) + np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) - r


def grid(w, h):
    return np.meshgrid((np.arange(w * BIG) + 0.5) / BIG - w / 2, h / 2 - (np.arange(h * BIG) + 0.5) / BIG)


def over(low, high):
    return high + low * (1 - high[..., 3:])


def solid(grey, a):
    c = grey if grey.ndim == 3 else np.repeat(grey[..., None], 3, -1)
    return np.concatenate([np.clip(c, 0, 1) * a[..., None], a[..., None]], -1)


def plate(w, h):  # sheet metal with crinkle paint, edges turned over, a groove, four screws
    x, y = grid(w, h)
    d = rounded(x, y, w, h, 7)
    e = 0.06
    ny = (rounded(x, y + e, w, h, 7) - rounded(x, y - e, w, h, 7)) / (2 * e)
    nx = (rounded(x + e, y, w, h, 7) - rounded(x - e, y, w, h, 7)) / (2 * e)
    slope = smooth(-3.2, -0.4, d)
    grey = 0.155 + 0.035 * (y / h) + slope * (0.17 * ny - 0.07 * nx)
    rng = np.random.default_rng(5)
    for size, k in ((3, 0.016), (7, 0.013), (400, 0.004)):
        n = rng.standard_normal((max(2, h * BIG // size + 2), max(2, w * BIG // size + 2))).astype("f4")
        n = np.array(Image.fromarray(n).resize((w * BIG, h * BIG), Image.BICUBIC))
        grey = grey + k * n * (1 - 0.6 * slope)
    line = h / 2 - 158  # where the message begins
    inside = np.abs(x) < w / 2 - 16
    grey = np.where(inside & (np.abs(y - line) < 0.6), 0.05, grey)
    grey = np.where(inside & (np.abs(y - line + 1.1) < 0.5), 0.27, grey)
    im = solid(np.stack([grey * 0.98, grey, grey * 1.045], -1), smooth(0.08, -0.08, d))
    s = render(screw, 16, 16)
    for sx in (-1, 1):
        for sy in (-1, 1):
            i, j = int((h / 2 - sy * (h / 2 - 9) - 8) * BIG), int((w / 2 + sx * (w / 2 - 9) - 8) * BIG)
            spot = im[i : i + s.shape[0], j : j + s.shape[1]]
            spot[:] = over(spot, s)
    return im


def lamp(w, h, colour):  # a caption light: frame, coloured glass, two bulbs behind it when it is on
    x, y = grid(w, h)
    frame, glass = rounded(x, y, w, h, 2.5), rounded(x, y, w - 5, h - 5, 1.5)
    grey = np.where(frame > -1.1, 0.10 + 0.22 * smooth(-h / 2, h / 2, y), 0.13)
    grey = np.where(glass < 1.2, 0.02, grey)
    im = solid(grey, smooth(0.08, -0.08, frame))
    if colour is None:
        c = np.array([0.075, 0.08, 0.085]) * (1 + 0.5 * (y / h))[..., None]
    else:
        bulbs = np.exp(-(((np.abs(x) - w * 0.22) / 17) ** 2) - (y / 9) ** 2)
        c = np.array(colour) * (0.42 + 0.5 * bulbs)[..., None] + 0.10 * bulbs[..., None]
    c = c + 0.045 * smooth(0.5, h / 2 - 3, y)[..., None]  # the sky in the glass
    return over(im, solid(c, smooth(0.08, -0.08, glass)))


ALL = {  # name: size, picture
    "start_plate": (480, 214, lambda: plate(480, 214)),
    "lamp_off": (96, 24, lambda: lamp(96, 24, None)),
    "lamp_green": (96, 24, lambda: lamp(96, 24, (0.05, 0.62, 0.22))),
    "lamp_amber": (96, 24, lambda: lamp(96, 24, (0.95, 0.52, 0.04))),
    "toggle_off": (52, 72, lambda: render(toggle(False), 52, 72)),
    "toggle_on": (52, 72, lambda: render(toggle(True), 52, 72)),
    "guard_off": (52, 84, lambda: render(guarded(False), 52, 84)),
    "guard_on": (52, 84, lambda: render(guarded(True), 52, 84)),
    "knob_idle": (64, 64, lambda: render(knob(-125), 64, 64)),
    "knob_fly": (64, 64, lambda: render(knob(35), 64, 64)),
}


def make(name):
    w, h, draw = ALL[name]
    im = draw()
    for size, scale in enumerate((1, 4 / 3, 2)):
        W, H = round(w * scale), round(h * scale)
        c = [np.array(Image.fromarray(im[..., i].astype("f4")).resize((W, H), Image.BOX)) for i in range(4)]
        a = np.maximum(c[3], 1e-6)
        px = np.stack([c[0] / a, c[1] / a, c[2] / a, c[3]], -1)
        Image.fromarray((np.clip(px, 0, 1) * 255 + 0.5).astype("uint8"), "RGBA").save(
            os.path.join(OUT, f"{name}_{size}.png"), optimize=True
        )
    return name


if __name__ == "__main__":
    with ProcessPoolExecutor(4) as pool:
        print(*pool.map(make, ALL))
