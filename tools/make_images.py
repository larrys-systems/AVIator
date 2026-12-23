# Draws the pictures of the flight display into AVIator/images: everything round or slanted that upright rectangles can't do.
#   python make_images.py [names]      needs Pillow; only the named ones, or all. The game keeps those it has shown open: close it to replace them.
# Three sizes: 0 for a window 1080 high, 1 for 1440, 2 for 2160.
# Sizes in hud.h's kImages have to match the ones here: 1 = one pixel of a window 1080 high.
import math
import os

from PIL import Image, ImageChops, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "images")
SS = 8


class Pic:
    def __init__(self, w, h, scale):
        ss = SS if w < 210 else SS // 2
        self.k = scale * ss
        self.w, self.h = round(w * scale), round(h * scale)
        self.im = Image.new("RGBA", (self.w * ss, self.h * ss), (0, 0, 0, 0))

    def layer(self, colour, alpha, draw):  # coverage first, then the colour: no dark edges
        m = Image.new("L", self.im.size, 0)
        draw(ImageDraw.Draw(m))
        m = m.point(lambda v: round(v * alpha))
        top = Image.new("RGBA", self.im.size, colour + (0,))
        top.putalpha(m)
        self.im = Image.alpha_composite(self.im, top)
        return self

    def s(self, *v):
        return [x * self.k for x in v]

    def disc(self, x, y, r, c, a=1.0):
        return self.layer(c, a, lambda d: d.ellipse(self.s(x - r, y - r, x + r, y + r), fill=255))

    def ring(self, x, y, r, t, c, a=1.0):
        return self.layer(
            c,
            a,
            lambda d: (
                d.ellipse(self.s(x - r - t / 2, y - r - t / 2, x + r + t / 2, y + r + t / 2), fill=255),
                d.ellipse(self.s(x - r + t / 2, y - r + t / 2, x + r - t / 2, y + r - t / 2), fill=0),
            ),
        )

    def line(self, pts, t, c, a=1.0):
        def go(d):
            p = [(x * self.k, y * self.k) for x, y in pts]
            r = t * self.k / 2
            d.line(p, fill=255, width=round(t * self.k))
            for x, y in p:
                d.ellipse((x - r, y - r, x + r, y + r), fill=255)

        return self.layer(c, a, go)

    def save(self, name, size):
        self.im.convert("RGBa").resize((self.w, self.h), Image.BOX).convert("RGBA").save(
            os.path.join(OUT, f"{name}_{size}.png"), optimize=True
        )


def arc(x, y, r, a, b, n=40):
    return [
        (x + r * math.cos(math.radians(a + (b - a) * i / n)), y + r * math.sin(math.radians(a + (b - a) * i / n)))
        for i in range(n + 1)
    ]  # degrees, clockwise from the right


G_GREEN, G_YELLOW, G_RED, G_WHITE, G_GREY = (
    (47, 227, 107),
    (255, 210, 31),
    (255, 45, 45),
    (242, 245, 247),
    (140, 148, 156),
)
FRAME = 12  # width of the bezel


class Bezel(Pic):  # moulded plastic with four screws around a black screen
    def __init__(self, w, h, scale):
        super().__init__(w, h, scale)
        self.W, self.H, self.scale = w, h, scale

    def shape(self, inset, r, blur=0):
        m = Image.new("L", self.im.size, 0)
        k = self.k
        ImageDraw.Draw(m).rounded_rectangle(
            [inset * k, inset * k, (self.W - inset) * k - 1, (self.H - inset) * k - 1], r * k, fill=255
        )
        return m

    def ramp(self, top, end):  # from top to bottom
        g = Image.new("L", (1, 256))
        g.putdata(range(256))
        g = g.resize(self.im.size)
        return Image.merge("RGB", [g.point(lambda v, a=a, b=b: round(a + (b - a) * v / 255)) for a, b in zip(top, end)])

    def put(self, colour, mask):
        top = (colour if isinstance(colour, Image.Image) else Image.new("RGB", self.im.size, colour)).convert("RGBA")
        top.putalpha(mask)
        self.im = Image.alpha_composite(self.im, top)
        return self

    def build(self):
        self.put(self.ramp((96, 101, 107), (14, 15, 17)), self.shape(0, 9))  # lit edge above, shadow below
        self.put(self.ramp((57, 60, 65), (36, 38, 42)), self.shape(1.2, 8))  # the face
        self.put(self.ramp((10, 11, 12), (88, 92, 98)), self.shape(FRAME - 2.6, 4))  # step down to the screen
        self.put((4, 5, 7), self.shape(FRAME - 1.4, 3))
        m = self.shape(FRAME, 2)
        self.im.putalpha(ImageChops.subtract(self.im.getchannel("A"), m))
        glass = Image.new("RGBA", self.im.size, (5, 7, 10, 0))
        glass.putalpha(m.point(lambda v: round(v * 0.95)))
        self.im = Image.alpha_composite(self.im, glass)
        for i, (x, y) in enumerate(
            [(6.6, 6.6), (self.W - 6.6, 6.6), (6.6, self.H - 6.6), (self.W - 6.6, self.H - 6.6)]
        ):
            self.disc(x, y, 4.1, (16, 17, 19))
            self.disc(x, y, 3.5, (120, 125, 131))
            self.disc(x, y + 0.35, 3.0, (84, 88, 94))
            a = math.radians(25 + 47 * i)
            for q in (a, a + math.pi / 2):
                self.line(
                    [(x - 1.9 * math.cos(q), y - 1.9 * math.sin(q)), (x + 1.9 * math.cos(q), y + 1.9 * math.sin(q))],
                    0.9,
                    (22, 23, 26),
                )

    def save(self, name, size):  # a grain in the plastic, always the same
        import random

        rnd = random.Random(7)
        self.im = self.im.convert("RGBa").resize((self.w, self.h), Image.BOX).convert("RGBA")
        px = self.im.load()
        f = FRAME * self.scale - 1
        for y in range(self.h):
            for x in range(self.w):
                if f < x < self.w - f and f < y < self.h - f:
                    continue
                r, g, b, a = px[x, y]
                n = rnd.randint(-5, 5)
                px[x, y] = (max(0, min(255, r + n)), max(0, min(255, g + n)), max(0, min(255, b + n)), a)
        self.im.save(os.path.join(OUT, f"{name}_{size}.png"), optimize=True)


def sheen(p):  # the sky in the glass
    w, h = p.im.size
    f = FRAME * p.k
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).polygon([(f, f), (w * 0.80, f), (w * 0.34, h - f), (f, h - f)], fill=255)
    g = Image.new("L", (1, 256))
    g.putdata([round(17 * (1 - i / 255) ** 1.6 + 3) for i in range(256)])
    g = g.resize((w, h))
    top = Image.new("RGBA", (w, h), (205, 225, 255, 0))
    top.putalpha(ImageChops.multiply(m, g))
    p.im = Image.alpha_composite(p.im, top)


def dial(
    p, top, arcs, lines, step
):  # 72 wide, middle 36,36; 0 at the lower left, 240 degrees round to top at the lower right
    c = 36
    at = lambda v: 150 + 240 * v / top
    p.disc(c, c, 35, (24, 27, 31)).disc(c, c, 33.6, (10, 12, 15))
    for a, b, col in arcs:

        def go(d, a=a, b=b):
            r = 31.5 * p.k
            d.arc([c * p.k - r, c * p.k - r, c * p.k + r, c * p.k + r], at(a), at(b), fill=255, width=round(4 * p.k))

        p.layer(col, 1, go)

    def tick(v, r0, r1, t, col):
        q = math.radians(at(v))
        p.line([(c + r0 * math.cos(q), c + r0 * math.sin(q)), (c + r1 * math.cos(q), c + r1 * math.sin(q))], t, col)

    v = 0
    while v <= top + 1e-6:
        big = round(v / step) % 2 == 0
        tick(v, 22.5 if big else 24.5, 27, 1.5 if big else 1, G_WHITE)
        v += step
    for v in lines:
        tick(v, 23, 32, 2.6, G_RED)


def scope(p):  # 176 wide: the rim with ticks every 30 degrees, and half the range dashed
    c = 88
    p.ring(c, c, 84, 1.3, G_GREY, 0.95)
    for a in range(0, 360, 30):
        q = math.radians(a)
        p.line(
            [(c + 80 * math.sin(q), c - 80 * math.cos(q)), (c + 84 * math.sin(q), c - 84 * math.cos(q))], 1.3, G_WHITE
        )
    for a in range(0, 360, 12):
        p.line(arc(c, c, 42, a, a + 5, 4), 1.1, G_GREY, 0.8)


ALL = [
    ("bezel_left", 392, 420, Bezel.build),
    ("bezel_right", 248, 476, Bezel.build),
    ("sheen_left", 392, 420, sheen),
    ("sheen_right", 248, 476, sheen),
    (
        "dial_rotor",
        72,
        72,
        lambda p: dial(p, 115, [(85, 94, G_YELLOW), (94, 105, G_GREEN), (105, 107, G_YELLOW)], [85, 107], 10),
    ),
    ("dial_torque", 72, 72, lambda p: dial(p, 115, [(0, 92, G_GREEN), (92, 102, G_YELLOW)], [102], 10)),
    ("dial_temp", 72, 72, lambda p: dial(p, 1000, [(0, 741, G_GREEN), (741, 791, G_YELLOW)], [791], 100)),
    (
        "hub",
        14,
        14,
        lambda p: p.disc(7, 7, 6.5, (20, 22, 25)).disc(7, 6.6, 5.2, (92, 97, 104)).disc(7, 7.2, 4.6, (58, 62, 67)),
    ),
    ("scope", 176, 176, scope),
]
if __name__ == "__main__":
    import sys

    only = sys.argv[1:]
    made = 0
    os.makedirs(OUT, exist_ok=True)
    for size, scale in enumerate((1, 4 / 3, 2)):
        for name, w, h, draw in ALL:
            if only and name not in only:
                continue
            p = (Bezel if draw is Bezel.build else Pic)(w, h, scale)
            draw(p)
            p.save(name, size)
            made += 1
    print(made, "pictures in", os.path.normpath(OUT))
