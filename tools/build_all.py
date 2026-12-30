#!/usr/bin/env python3
"""Cryoz: build and check everything with Akai's MPC Plugin SDK.

    python tools/build_all.py     native build, skin + previews, logo check, native + arm32 + arm64, UI preview,
                                  host_sim, the plugin's own tests, preset report check, zip in dist/

The 3D pages are baked separately (python tools/stomp3d/bake.py [--page=more], needs Blender); tools/chassis*/ hold the
results, so this needs only Pillow and numpy. MPC_SDK=/path/to/sdk builds it from anywhere else.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
NAME, SLUG = "Cryoz", "cryoz"


def step(title, cmd):
    print("== " + title, flush=True)
    if subprocess.call(cmd, cwd=SDK) != 0:
        sys.exit("FAILED: " + title)


def main():
    py = sys.executable
    build = [py, os.path.join(SDK, "tools", "build.py"), PROJ]
    step("native build (parameter list for the skin)", build + ["--target", "native"])
    step("skin", [py, os.path.join(HERE, "make_skin.py"), os.path.join(PROJ, "build", "params.json"), os.path.join(PROJ, "skins"),
                  "--preview", os.path.join(PROJ, "docs", "skin-preview")])
    step("logo check", [py, os.path.join(SDK, "plugins", "GreasyCratez-Handbook", "tools", "logo_check.py"), PROJ])
    step("native + arm32 + arm64, validate", build)
    step("UI preview", [py, os.path.join(SDK, "tools", "preview_ui.py"), PROJ])
    dll = os.path.join(PROJ, "build", "native", SLUG + (".dll" if os.name == "nt" else ".so"))
    step("host_sim", [os.path.join(SDK, ".sdk-tools", "host_sim" + (".exe" if os.name == "nt" else "")), dll, "test", "--wav", os.path.join(PROJ, "build", "test.wav")])
    step("engine and panel tests", [py, os.path.join(HERE, "run_tests.py")])
    exe = os.path.join(SDK, ".sdk-tools", "preset_report_check.exe")
    if os.path.isfile(exe):
        step("preset report check", [exe, dll])
    step("package (dist/)", [py, os.path.join(SDK, "tools", "package.py"), PROJ, "--out", os.path.join(PROJ, "dist")])
    print("\nOutput: " + os.path.join(PROJ, "build", "GreasyCratez - VST - " + NAME))


if __name__ == "__main__":
    main()
