"""Cryoz's baked pages as stomp3d scenes, in flat page positions: an upright pale-silver pedal printed in thin black, and
its gunmetal deck (PEDAL), and one more deck (MORE) on the butcher-block desk. make_skin.py --scene exports them,
tools/stomp3d/bake.py bakes tools/chassis*/. The face keeps the places of the pedal it is a study of; the diagrams, the
pixel lettering, the words and every mark are our own.
MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin     # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
BOLD = os.path.join(HERE, "fonts", "TitilliumWeb-Bold.ttf")

SILVER = (190, 188, 178)            # aged pale silver
INK = (16, 16, 18)
DECK_COL = (52, 57, 64)             # cold gunmetal
ICE = (232, 238, 238)
HEAD = (158, 206, 214)
RULE = (100, 110, 122)
GLASS = (9, 12, 15)

# ---- the pedal (upright, 0.78 : 1) --------------------------------------------------------------------------------
PEDAL = (24, 12, 470, 604)
COLX = (104, 259, 414)
ROW_Y = (105, 262)
NAME_Y = (175, 332)
CASE_KNOB = 76
FACE = (("Rate", 0, 0), ("Space", 1, 0), ("Level", 2, 0), ("Depth", 0, 1), ("Mix", 1, 1), ("Feedback", 2, 1))
LAMP = (414, 392)
FOOT = (414, 505)
FOOT_D = 74
ART = (48, 360, 292, 108)           # x, y, w, h of the diagram field
WORD = (50, 482, 6)                 # x, y, pixel size of our lettering
MARK = (150, 565, 92)

# ---- the decks -----------------------------------------------------------------------------------------------------
DECK = (512, 12, 752, 604)
WIDE = (24, 12, 1232, 604)
COLS = dict(pedal=(640, 889, 1138), more=(486, 794))
HEADS = dict(pedal=("ROOM", "MOTION", "TONE"), more=("EXTRAS", "PLAY"))
ROWS = (222, 328, 434, 540)
HEAD_Y = 160
DECK_KNOB = 56
KX, VX, WIN_W, WIN_H = -56, 36, 108, 29
SCOPE = (536, 30, 704, 96)          # the picture of the six taps
TAP_X = (560, 1176)                 # x of 0 ms and 200 ms
TAPS = (396, 662, 1194, 1726, 2790, 3328)

# our own 5 x 7 pixel letters
PIX = {"C": ("01110", "10001", "10000", "10000", "10000", "10001", "01110"),
       "R": ("11110", "10001", "10001", "11110", "10100", "10010", "10001"),
       "Y": ("10001", "10001", "01010", "00100", "00100", "00100", "00100"),
       "O": ("01110", "10001", "10001", "10001", "10001", "10001", "01110"),
       "Z": ("11111", "00001", "00010", "00100", "01000", "10000", "11111")}


def styles():
    return {"case": dict(shape="dome", skirt=(14, 14, 15), cap_color=(19, 19, 21), rough=.42, coat=.2, flutes=28, cap=.74, height=.34),
            "deck": dict(shape="dome", skirt=(14, 14, 15), cap_color=(19, 19, 21), rough=.44, coat=.18, flutes=28, cap=.76, height=.26)}


def pixel_word(d, x, y, s, text, col):
    for i, ch in enumerate(text):
        for r, row in enumerate(PIX[ch]):
            for c, bit in enumerate(row):
                if bit == "1":
                    a, b = x + i * 6.3 * s + c * s, y + r * s
                    d.rectangle([a, b, a + s - .9, b + s - .9], fill=col + (255,))


def diagrams(d):
    """Sleep, drawn as an instrument would plot it: breathing curves, a capsule with its sleeper, a star chart."""
    ink = INK + (255,)
    x0, y0, w, h = ART
    line = lambda pts, wd=1.3: d.line(pts, fill=ink, width=wd)  # noqa: E731
    # three breaths, each slower and shallower than the one above
    for k, (per, amp) in enumerate(((46, 11), (66, 8), (98, 5))):
        base = y0 + 16 + k * 24
        line([(x0 + i, base - amp * (math.sin(math.pi * i / per) ** 6)) for i in range(0, 171)])
        for i in range(0, 171, 10):
            line([(x0 + i, base + 4), (x0 + i, base + 6)], 1)
    # the capsule: a long pod with a window, and a dormouse curled up in it
    cx, cy = x0 + 232, y0 + 46
    d.rounded_rectangle([cx - 46, cy - 30, cx + 46, cy + 30], radius=30, outline=ink, width=2)
    pale = SILVER + (255,)
    d.ellipse([cx - 14, cy - 16, cx + 30, cy + 22], fill=ink)                          # the curled body
    d.ellipse([cx - 30, cy - 4, cx - 2, cy + 22], fill=pale, outline=ink, width=2)     # the head, tucked in front
    d.ellipse([cx - 28, cy - 13, cx - 17, cy - 2], fill=ink)                           # ears
    d.ellipse([cx - 12, cy - 13, cx - 1, cy - 2], fill=ink)
    d.arc([cx - 24, cy + 1, cx - 14, cy + 11], 20, 160, fill=ink, width=2)             # a shut eye
    d.ellipse([cx - 31, cy + 10, cx - 27, cy + 14], fill=ink)                          # nose
    d.arc([cx - 6, cy - 9, cx + 24, cy + 19], -80, 120, fill=pale, width=4)            # the tail over it
    for k, s in enumerate((5, 7, 9)):
        zx, zy = cx + 30 + k * 9, cy - 34 - k * 9
        line([(zx, zy), (zx + s, zy), (zx, zy + s), (zx + s, zy + s)], 1)
    for dx in (-46, 46):
        line([(cx + dx, cy), (cx + dx * 1.3, cy)], 1.5)
    # the star chart, lines running out from one point low on the left
    ox, oy = x0 + 6, y0 + h + 2
    rng = random.Random(190)
    stars = [(x0 + 34, y0 + 90), (x0 + 78, y0 + 104), (x0 + 130, y0 + 88), (x0 + 172, y0 + 102), (x0 + 222, y0 + 92), (x0 + 282, y0 + 104)]
    for a, b in zip([(ox, oy)] + stars, stars):
        line([a, b], 1)
    for sx, sy in stars:
        r = rng.uniform(1.6, 3.2)
        d.ellipse([sx - r, sy - r, sx + r, sy + r], fill=ink)


def _pedal(sc):
    pr = sc.print
    d = pr.d
    clean = dict(track=1.6, bold=.3)
    for name, c, r in FACE:
        pr.text((COLX[c], NAME_Y[r]), name.upper(), BOLD, 19, INK, **clean)
    pr.text((70, 36), "OUT", BOLD, 18, INK, **clean)
    pr.text((448, 36), "IN", BOLD, 18, INK, **clean)
    x, y = COLX[1], 36
    d.arc([x - 9, y - 9, x + 9, y + 9], -60, 240, fill=INK + (255,), width=2.4)
    d.line([(x, y - 13), (x, y - 1)], fill=INK + (255,), width=2.4)
    for a, b in ((118, x - 28), (x + 28, 424)):
        d.line([(a, y), (b, y)], fill=INK + (255,), width=1)
        d.ellipse([a - 2, y - 2, a + 2, y + 2], fill=INK + (255,))
    diagrams(d)
    wx, wy, s = WORD
    pixel_word(d, wx, wy, s, "CRYOZ", INK)
    pr.note("CRYOZ", (wx, wy, wx + 30.2 * s, wy + 7 * s), None, INK, wide=True)
    pr.text((FOOT[0], 572), "ENGAGE", BOLD, 18, INK, **clean)
    pr.mark(gc_mark, *MARK, INK)


def tap_x(ms):
    return TAP_X[0] + (TAP_X[1] - TAP_X[0]) * ms / 200.0


def _deck(sc, page, widgets):
    pr = sc.print
    d = pr.d
    cols = COLS[page]
    for x, t in zip(cols, HEADS[page]):
        pr.text((x, HEAD_Y), t, BOLD, 21, HEAD, track=2.4)
    for a, b in zip(cols, cols[1:]):
        d.line([((a + b) / 2, HEAD_Y - 10), ((a + b) / 2, 590)], fill=RULE, width=1.2)
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], BOLD, 19, ICE, track=.8)
    if page == "pedal":
        x, y, w, h = SCOPE
        d.rounded_rectangle([x, y, x + w, y + h], radius=10, fill=GLASS + (255,))
        base = y + h - 24
        d.line([(tap_x(0), base), (tap_x(200), base)], fill=(70, 90, 100), width=1.4)
        for ms in range(0, 201, 25):
            d.line([(tap_x(ms), base), (tap_x(ms), base + 5)], fill=(70, 90, 100), width=1.2)
        for ms in (50, 100, 150):
            pr.text((tap_x(ms), base + 14), "%d" % ms, SEMI, 17.5, ICE, track=0)
        pr.text((tap_x(200) + 30, base + 14), "ms", SEMI, 17.5, ICE, track=0)
    else:
        pr.text((190, 160), "BEYOND THE PEDAL", BOLD, 22, HEAD, track=1.6)
        for i, t in enumerate(("Noise: the hiss of the buckets.", "Duck: the room steps back.", "Tails: bypass rings out.", "Freeze: the room holds.")):
            pr.text((190, 214 + i * 36), t, SEMI, 19, ICE, track=.4)
        pr.mark(gc_mark, 1080, 530, 110, HEAD)


def build(page, widgets):
    face = page == "pedal"
    slabs = []
    if face:
        slabs.append(dict(id="pedal", rect=list(PEDAL), height=.92, radius=18, color=SILVER, finish="brushed", bevel=.07, collars=()))
    slabs.append(dict(id="deck", rect=list(DECK if face else WIDE), height=.40, radius=16, color=DECK_COL, finish="powder", bevel=.07))
    sc = stomp3d.Scene(slabs=slabs, styles=styles(), camera=dict(zoom=.975, sy=-.004), samples=72)
    if face:
        _pedal(sc)
    _deck(sc, page, widgets)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(118, 130, 142), key=(60, 66, 74))
    return sc
