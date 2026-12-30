#!/usr/bin/env python3
"""Compile and run tests/*_test.cpp with the SDK's own compiler, one after the other.   python tools/run_tests.py [engine_test ...]"""
import os
import subprocess
import sys

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
venv = os.path.join(SDK, ".sdk-tools", "zigenv", "Scripts" if os.name == "nt" else "bin", "python" + (".exe" if os.name == "nt" else "3"))
os.makedirs(os.path.join(PROJ, "build"), exist_ok=True)
bad = 0
for name in sys.argv[1:] or ("engine_test", "panel_test"):
    exe = os.path.join(PROJ, "build", name + ".exe")
    r = subprocess.run([venv, "-m", "ziglang", "c++", "-std=c++17", "-O2", "-D_USE_MATH_DEFINES", "-I" + os.path.join(SDK, "framework"), os.path.join(PROJ, "tests", name + ".cpp"), "-o", exe], capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr[-6000:])
    r = subprocess.run([exe], capture_output=True, text=True)
    with open(os.path.join(PROJ, "build", name + ".log"), "w", encoding="utf-8", newline="\n") as f:
        f.write(r.stdout)
    print("== %s\n%s" % (name, r.stdout), flush=True)
    bad |= r.returncode
sys.exit(1 if bad else 0)
