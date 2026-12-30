#!/usr/bin/env python3
"""Cryoz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL   the pedal (six knobs, the red lamp, the footswitch) and its deck: ROOM, MOTION, TONE and the six taps.
  MORE    noise, duck, tails, freeze, output, engage.
  BENT    the circuit-bent board (tools/bent_board.py + tools/bent_spec.py).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir> [--page more]]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_overlay_data, overlay_component)  # noqa: E402
import bent_board  # noqa: E402
import bent_spec  # noqa: E402
import face3d as F  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

VALUE_COL = (226, 240, 242)
SS = 4
PAGES = ("pedal", "more")
TABS = dict(pedal="PEDAL", more="MORE")
COLUMNS = dict(pedal=[["Space", "Feedback", "Mix", "Level"], ["Rate", "Depth", "Sync", "Width"], ["Voicing", "Grit", "Damp", "Low Keep"]],
               more=[["Noise", "Duck", "Tails", "Freeze"], ["Output", "Engage"]])

INFO = {}      # name -> params.json row


def load_params(path):
    with open(path, encoding="utf-8") as f:
        rows = json.load(f)["params"]
    INFO.clear()
    INFO.update({p["name"]: p for p in rows})


def idx(name):
    return INFO[name]["index"]


def H(name):
    return "Parameter %d" % idx(name)


# ------------------------------------------------------------------------------------------------------------------
# widget tables (FLAT positions)
# ------------------------------------------------------------------------------------------------------------------
def pill(w_, on, size, text):
    ink = (12, 16, 20) if on else F.ICE
    im = Image.new("RGBA", (w_["w"] * SS, w_["h"] * SS), ((202, 230, 232) if on else ink) + (0,))
    d = ImageDraw.Draw(im)
    cx, cy = im.width / 2, im.height / 2
    if on:
        tw = stomp3d.text_width(F.SEMI, int(size * SS), text, 0) + 14 * SS
        d.rounded_rectangle([cx - tw / 2, cy - 17 * SS, cx + tw / 2, cy + 17 * SS], radius=7 * SS, fill=(202, 230, 232, 255))
    f = ImageFont.truetype(F.SEMI, int(size * SS))
    d.text((cx, cy + size * SS * .35), text, font=f, fill=ink + (255,), anchor="ms")
    return im.resize((w_["w"], w_["h"]), Image.LANCZOS)


def deck_widgets(page):
    wg = []

    def knob(p, x, y):
        wg.append(dict(kind="knob", param=p, cx=x + F.KX, cy=y, wx=x + F.VX, wy=y + 14, size=F.DECK_KNOB, style="deck", ww=F.WIN_W, wh=F.WIN_H,
                       label=p.upper(), label_at=(x + F.VX, y - 20)))

    def key(p, x, y, off, on):
        wg.append(dict(kind="button", param=p, id="key " + p, cx=x, cy=y + 12, w=140, h=48, sizes=[20], text=off, text_on=on, lit=(150, 214, 220), ink=F.ICE, ink_on=(12, 16, 20),
                       off="key_%s_off.png" % p.lower(), on="key_%s_on.png" % p.lower(), pad=10, pad_y=10, pure=1.0, glow=.55, label=p.upper(), label_at=(x, y - 28)))

    for c, col in enumerate(COLUMNS[page]):
        for r, p in enumerate(col):
            x, y = F.COLS[page][c], F.ROWS[r]
            if p == "Voicing":
                for i, t in enumerate(("FIRST", "SECOND")):
                    wg.append(dict(kind="legend", param=p, idx=i, n=2, x=x - 92 + 92 * i, y=y - 8, w=92, h=50, text=t, size=20, track=.4,
                                   draw_img=lambda w_, on, t=t: pill(w_, on, 20, t), img="voicing_%d" % i))
                wg[-1].update(label="VOICING", label_at=(x, y - 26))
            elif p in ("Tails", "Freeze"):
                key(p, x, y, "OFF", "ON")
            elif p == "Engage":
                key(p, x, y, "BYPASSED", "ENGAGED")
            else:
                knob(p, x, y)
    return wg


def face_widgets():
    wg = []
    for name, c, r in F.FACE:
        wg.append(dict(kind="knob", id="face " + name, param=name, cx=F.COLX[c], cy=F.ROW_Y[r], wy=None, size=F.CASE_KNOB, style="case"))
    wg.append(dict(kind="led", param="Engage", id="lamp Engage", cx=F.LAMP[0], cy=F.LAMP[1], r=14, strip="led_engage.png", frames=2, glow_box=64,
                   colors=[(255, 30, 24)], off=(92, 16, 18)))
    wg.append(dict(kind="stomp", id="stomp Engage", param="Engage", cx=F.FOOT[0], cy=F.FOOT[1], size=F.FOOT_D))
    return wg


def scene_widgets(page):
    if page != "pedal":
        return deck_widgets(page)
    return face_widgets() + deck_widgets(page)


# ------------------------------------------------------------------------------------------------------------------
# our own live picture: the six taps, spreading with Space
# ------------------------------------------------------------------------------------------------------------------
def taps_strip(ch):
    x, y, w, h = F.SCOPE
    a, b = ch.at(F.tap_x(0) - 8, y + 7), ch.at(F.tap_x(200) + 8, y + h - 25)
    box = [int(round(a[0])), int(round(a[1])), int(round(b[0] - a[0])), int(round(b[1] - a[1]))]
    bw, bh = box[2:]
    frames = 64
    strip = Image.new("RGBA", (bw, bh * frames), (0, 0, 0, 0))
    heights = (.56, .66, .52, .62, .48, .96)            # the tap weights of src/cz_engine.h
    for f in range(frames):
        t = 40 * 5 ** (f / (frames - 1))
        im = Image.new("RGBA", (bw * SS, bh * SS), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        for st, hh in zip(F.TAPS, heights):
            px = (ch.at(F.tap_x(t * st / 3328), y + h - 25)[0] - box[0]) * SS
            top = bh * SS * (1 - hh)
            d.line([(px, top), (px, bh * SS)], fill=(150, 226, 236, 255), width=4 * SS)
            d.ellipse([px - 5 * SS, top - 2 * SS, px + 5 * SS, top + 8 * SS], fill=(232, 250, 252, 255))
        strip.paste(im.resize((bw, bh), Image.LANCZOS), (0, f * bh))
    return dict(name="six taps", param="Space", box=box, strip="taps.png", frames=frames, film=strip)


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
R = "%d %d %d %d"
BGC = "ff5e4330"


def film_image(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))


def page_children(page, ch, placed, extra):
    children = []
    for w in extra:
        children.append(entry(w["name"], "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=[("Data", H(w["param"]))]))
    order = {"led": 0, "knob": 1, "legend": 2, "button": 3, "stomp": 4}
    for w in sorted(placed, key=lambda w_: order[w_["kind"]]):
        remap = [("Data", H(w["param"]))]
        if w["kind"] == "legend":
            children.append(entry("%s %d" % (w["param"], w["idx"]), "Button", button_data(w["img"] + "_on.png", w["img"] + "_off.png", w["idx"], w["n"]),
                                  R % (w["x"], w["y"], w["w"], w["h"]), "No", "Hide", "Always", remap=remap))
        else:
            children.append(skin.entry_for(w, H, remap))
    return children


def no_repeats(definitions, names):
    for what, got in (("component definition", definitions), ("control", names)):
        twice = sorted({n for n in got if got.count(n) > 1})
        if twice:
            sys.exit("make_skin: %s name used twice: %s" % (what, ", ".join(twice)))


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = idx(p)
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    cols = [COLUMNS[p] for p in PAGES] + [bent_spec.qlink_columns(bent_spec.SPEC)]
    entries = [obj(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c))) for i, c in enumerate(cols)]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(COLUMNS["pedal"])))


# ------------------------------------------------------------------------------------------------------------------
def render_preview(bg, placed, extra, assets, demo, texts, rects=()):
    def norm(p):
        return float(demo.get(p, INFO[p]["default"]))
    im = bg.convert("RGBA")
    font = ImageFont.truetype(F.SEMI, 21)
    for w in extra:
        im.alpha_composite(stomp3d.frame(assets[w["strip"]], int(round(norm(w["param"]) * (w["frames"] - 1))), w["frames"]), tuple(w["box"][:2]))
    for w in placed:
        if w.get("layer") is not None and int(round(norm("Layer"))) != w["layer"]:
            continue
        if w["kind"] == "legend":
            on = int(round(norm(w["param"]) * (w["n"] - 1))) == w["idx"]
            im.alpha_composite(assets[w["img"] + ("_on.png" if on else "_off.png")], (w["x"], w["y"]))
        else:
            p = INFO[w["param"]]
            skin.preview(im, w, assets, norm, texts.get(w["param"], p["display"]), font, VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene")
    ap.add_argument("--page", default="pedal")
    a = ap.parse_args()
    load_params(a.params)
    if a.scene:
        F.build(a.page, [{k: v for k, v in w.items() if k != "draw_img"} for w in scene_widgets(a.page)]).export(a.scene)
        return
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    line = dict(color=(248, 250, 250), edge=(6, 6, 8, 235))
    pointers = {"case": dict(line, width=6.0, r0=.16), "deck": dict(line, width=5.4, r0=.16)}
    pages, defs = {}, {}
    for page in PAGES:
        ch = stomp3d.Chassis(os.path.join(HERE, "chassis" if page == "pedal" else "chassis_" + page))
        placed = skin.place(ch, scene_widgets(page))
        extra = [taps_strip(ch)] if page == "pedal" else []
        skin.save_parts(ch, placed, save, pointers, F.SEMI)
        for w in extra:
            save(w["strip"], w["film"])
        defs.update(skin.defs(placed, VALUE_COL, height=25.0))
        bg = ch.background().convert("RGB")
        bg.save(os.path.join(a.out, "bg_%s.png" % page), optimize=True)
        parts = [w for w in placed if not str(w.get("id", "")).startswith(("face", "stomp", "lamp"))]
        rects = [skin.qrect(parts, c, pad=2, ch=ch) for c in COLUMNS[page]]
        pages[page] = dict(ch=ch, placed=placed, extra=extra, rects=rects, bg=bg)

    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    all_defs = list(defs.items()) + [("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC))]
    tabs, names = [], []
    for k, page in enumerate(PAGES):
        g = pages[page]
        children = page_children(page, g["ch"], g["placed"], g["extra"])
        names += [dict(dict(c)["componentData"])["name"] + " @" + page for c in children]
        tabs.append(obj(("version", 1), ("tabName", TABS[page]), ("fnKeyIndex", k), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], children, BGC, bg_image="bg_%s.png" % page)), ("qlinkBoundsData", g["rects"])))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    all_defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 2), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff14181c", bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    repl = [obj(("key", H(n)), ("value", list(p["choices"]))) for n, p in INFO.items() if p["kind"] == "choice"]
    repl += [obj(("key", H(n)), ("value", ["Off", "On"])) for n, p in INFO.items() if p["kind"] == "bool"]
    no_repeats([k for k, _ in all_defs], names)
    tui = obj(("pageData", obj(("version", 1),
                               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in all_defs]))),
                               ("replacementStrings", repl), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))))
    for name, data in (("TUI.json", tui), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        g, m = pages["pedal"], pages["more"]
        moved = {"Space": 1.0, "Feedback": .92, "Mix": .8, "Depth": .7, "Engage": 0, "Voicing": 0, "Sync": .5}
        shots = [("PEDAL (clean)", render_preview(g["bg"], g["placed"], g["extra"], assets, {}, {})),
                 ("PEDAL (Q-Links)", render_preview(g["bg"], g["placed"], g["extra"], assets, {}, {}, g["rects"])),
                 ("PEDAL (bypassed)", render_preview(g["bg"], g["placed"], g["extra"], assets, moved, {"Space": "200 ms", "Feedback": "92 %", "Rate": "1/4", "Sync": "1/4"})),
                 ("MORE", render_preview(m["bg"], m["placed"], [], assets, {}, {})),
                 ("BENT", bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO))]
        for name, im in shots:
            im.convert("RGB").save(os.path.join(a.preview, "Cryoz - %s.png" % name))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
