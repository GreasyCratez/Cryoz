#!/usr/bin/env python3
"""Render build/demos/, print level and balance figures for each, and draw spectrograms (build/demos/spec_*.png).
    python tools/demos.py"""
import glob
import os
import subprocess
import sys
import wave

import numpy as np
from PIL import Image, ImageDraw

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
D = os.path.join(PROJ, "build", "demos")
os.makedirs(D, exist_ok=True)
zig = os.path.join(SDK, ".sdk-tools", "zigenv", "Scripts", "python.exe")
exe = os.path.join(PROJ, "build", "demo.exe")
subprocess.check_call([zig, "-m", "ziglang", "c++", "-std=c++17", "-O2", "-D_USE_MATH_DEFINES", "-I" + os.path.join(SDK, "framework"), os.path.join(PROJ, "tests", "demo.cpp"), "-o", exe])
subprocess.check_call([exe, D])


def load(p):
    with wave.open(p) as w:
        return np.frombuffer(w.readframes(w.getnframes()), "<i2").reshape(-1, 2).astype(float) / 32768


def db(v):
    return 20 * np.log10(max(v, 1e-9))


def spec(x):
    n, hop = 1024, 512
    m = x.mean(axis=1)
    f = np.array([np.abs(np.fft.rfft(m[i:i + n] * np.hanning(n))) for i in range(0, len(m) - n, hop)]).T / 256
    g = np.clip((20 * np.log10(f + 1e-9) + 90) / 90, 0, 1)[::-1]
    return Image.fromarray((g * 255).astype("uint8")).resize((520, 220))


names = sorted(glob.glob(os.path.join(D, "*.wav")))
print("%-34s peak   rms   <100  100-1k  1k-4k  >4k (share %%)  side" % "")
for p in names:
    x = load(p)
    m = x.mean(axis=1)
    f = np.abs(np.fft.rfft(m)) ** 2
    hz = np.fft.rfftfreq(len(m), 1 / 44100)
    tot = f.sum()
    sh = [100 * f[(hz >= a) & (hz < b)].sum() / tot for a, b in ((0, 100), (100, 1000), (1000, 4000), (4000, 30000))]
    print("%-34s %.2f %6.1f   %5.1f %6.1f %6.1f %5.2f   %6.1f" % (os.path.basename(p)[:-4], np.abs(x).max(), db(np.sqrt((x ** 2).mean())), *sh,
                                                                 db(np.sqrt(((x[:, 0] - x[:, 1]) ** 2).mean() / 4) / max(np.sqrt((m ** 2).mean()), 1e-9))))
for s in ("drums", "808", "chord", "bass"):
    files = [p for p in names if os.path.basename(p).startswith(s + "__")]
    files.sort(key=lambda p: "dry" not in p)
    sheet = Image.new("L", (1040, 240 * ((len(files) + 1) // 2)), 0)
    for i, p in enumerate(files):
        at = (520 * (i % 2), 240 * (i // 2))
        sheet.paste(spec(load(p)), (at[0], at[1] + 18))
        ImageDraw.Draw(sheet).text((at[0] + 4, at[1] + 4), os.path.basename(p)[:-4], fill=255)
    sheet.save(os.path.join(D, "spec_%s.png" % s))
