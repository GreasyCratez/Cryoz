"""bent_spec.py - Cryoz's BENT page: what goes on the board (drawn by tools/bent_board.py, the family's shared board).

The board is the room's workings: the crystal that clocks the line, the long chip with its row of buckets and six tap
legs, the loop back round. The bends:
  LIFT     a tap leg lifted off its pad now and then     -> echoes go missing and return
  STARVE   the clock starved                             -> the pitch sags under loud playing
  LEAK     the buckets leak                              -> the late taps fade and drop out
  SHUFFLE  the tap legs wired out of order               -> another room
  DRIFT    the bias voltage drifting                     -> lopsided, gating grit
  WHINE    the clock bleeding into the output            -> a whistle that follows Space
  LOOP     STOCK / INVERT / SHORT: where the loop returns
  BEND     the toggle that switches all of it in (down = the stock pedal)
Frost-silver solder mask (the pedal's own silver), a dormouse asleep in a space capsule in the copper, REV GC-190.

Q-Links in COLUMNS (the house direction): the shared bent_board.py draws two rows of four panels, so this file
registers a two-column layout at run time (as other plugins of the family do); bent_board.py stays byte-identical.
"""
import math

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

import bent_board as bb

bb.MASKS["frost"] = dict(sub=(52, 58, 66), pour=(92, 100, 110), hi=(104, 112, 122), hi2=(132, 142, 154), hatch=(126, 136, 148),
                         panel=(20, 24, 30), line=(226, 234, 240), dim=(232, 238, 244), edge=(30, 34, 40), bevel=(140, 150, 162))

# ---- the dormouse in its capsule -----------------------------------------------------------------------------------
_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "dormouse":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    oval = lambda cx, cy, rx, ry, fill=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=fill)  # noqa: E731
    d.rounded_rectangle([at(0, 14), at(150, 130)], radius=bb.P(58 * s), outline=255, width=int(bb.P(7 * s)))     # the capsule
    for px in (20, 130):
        oval(px, 72, 3.5, 3.5)
    oval(84, 78, 38, 30)                                                            # the curled body
    oval(56, 84, 22, 20)                                                            # the head
    oval(47, 63, 9, 9)                                                              # ears
    oval(68, 62, 9, 9)
    oval(47, 63, 4, 4, 0)
    oval(68, 62, 4, 4, 0)
    d.arc([at(42, 74), at(56, 88)], 25, 160, fill=0, width=int(bb.P(2 * s)))        # a shut eye
    oval(37, 92, 3.5, 3, 0)                                                         # nose
    d.arc([at(30, 40), at(128, 118)], -70, 110, fill=0, width=int(bb.P(15 * s)))    # the tail, wrapped over
    d.arc([at(33, 43), at(125, 115)], -70, 110, fill=255, width=int(bb.P(10 * s)))
    for k, z in enumerate((9, 12, 15)):                                             # sleep
        zx, zy = 112 + k * 15, 6 - k * 13
        d.line([at(zx, zy), at(zx + z, zy), at(zx, zy + z), at(zx + z, zy + z)], fill=255, width=int(bb.P(2.4 * s)))
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    """row 0 = the left column (spec "top"), row 1 = the right column (spec "bottom"); col = place, top to bottom."""
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -----------------------------------------------------------------------------------------------------
CHIP = (640, 286)


def parts(d, lyr):
    _ = lyr
    bb.dip(d, CHIP[0], CHIP[1], 24, 300, 70, ("BUCKET LINE", "3328 STAGES"), socket=True, print_size=15)
    for k, st in enumerate((396, 662, 1194, 1726, 2790, 3328)):                    # the six tap legs
        x = CHIP[0] - 140 + 280 * st / 3328
        d.line([(bb.P(x), bb.P(CHIP[1] + 40)), (bb.P(x), bb.P(CHIP[1] + 92))], fill=bb.GOLD_HI + (255,), width=int(bb.P(2.4)))
        bb.silk_text(d, (x, CHIP[1] + 106), "%d" % (k + 1), 15, anchor="mm")
    bb.crystal(d, 470, 92, "CLOCK")
    bb.trimpot(d, 806, 98, 28, 65)
    bb.silk_text(d, (786, 91), "BIAS", 13, anchor="ra")
    bb.ceramic(d, 462, 420, 13, "1n")
    bb.electrolytic(d, 470, 520, 22, "47u")
    bb.film_box(d, 852, 420, 50, 26, "LOOP")


SPEC = dict(
    mask="frost",
    title="CRYOZ",
    rev="REV GC-190",
    mascot=("dormouse", 566, 56, 0.9),
    seed=190,
    top=[
        dict(kind="knob", param="Lift", name="Lift", pad_dx=LPAD, to=(490, 326),
             path=[lpad(0), (364, lpad(0)[1]), (400, 182), (400, 326), (490, 326)]),
        dict(kind="knob", param="Starve", name="Starve", pad_dx=LPAD, to=(448, 92),
             path=[lpad(1), (364, lpad(1)[1]), (380, lpad(1)[1] - 16), (380, 108), (396, 92), (448, 92)]),
        dict(kind="knob", param="Leak", name="Leak", pad_dx=LPAD, to=(449, 420),
             path=[lpad(2), (366, lpad(2)[1]), (400, 420), (449, 420)]),
        dict(kind="knob", param="Shuffle", name="Shuffle", pad_dx=LPAD, to=(440, 520),
             path=[lpad(3), (366, lpad(3)[1]), (382, lpad(3)[1] - 16), (382, 536), (398, 520), (440, 520)]),
    ],
    bottom=[
        dict(kind="knob", param="Drift", name="Drift", pad_dx=RPAD, to=(806, 84),
             path=[rpad(0), (822, rpad(0)[1]), (806, rpad(0)[1] + 16), (806, 84)]),
        dict(kind="knob", param="Whine", name="Whine", pad_dx=RPAD, to=(902, 420),
             path=[rpad(1), (948, 381), (932, 420), (902, 420)]),
        dict(kind="seg", param="Loop", name="Loop", options=["Stock", "Invert", "Short"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(492, 92), (540, 92), (560, 112), (560, 230)],                        # the clock into the line
        [(490, 326), (490, 300)],
        [(475, 420), (540, 420), (560, 400), (560, 340)],
        [(492, 520), (520, 520), (540, 500)],
        [(806, 112), (806, 210), (790, 240)],                                  # bias
        [(877, 420), (900, 390), (900, 286), (795, 286)],                      # round the loop
    ],
    vias=[(540, 500), (790, 240)],
    parts=parts,
    tape=[],
    wires=[((852, 434), (700, 520), (520, 470), (492, 340), (236, 236, 236))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(930, 40, 5),
    notes=[
        (386, 52, "clock goes hungry", 17, -3),
        (346, 250, "leg is loose", 18, -3),
        (392, 446, "buckets drip", 18, -2),
        (364, 556, "wrong legs!", 18, -3),
        (712, 134, "bias wanders", 17, -3),
        (846, 462, "hear the clock", 17, -3),
    ],
    arrows=[],
    skulls=[(650, 514, 11)],
    stars=[(360, 30), (930, 560)],
    tag=(744, 512),
    legend=(574, 566),
)

PRODUCT = "Cryoz"
TABS = ["PEDAL", "MORE", "BENT"]
ACTIVE = 2
DEMO = {"Lift": (0.35, "35 %"), "Starve": (0.2, "20 %"), "Leak": (0.15, "15 %"), "Shuffle": (0.0, "0 %"),
        "Drift": (0.6, "60 %"), "Whine": (0.45, "45 %"), "Loop": (0, ""), "Bend": (1, "")}
