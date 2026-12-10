#!/usr/bin/env python3
"""Lightweight .pyxapp launcher using our native C Pyxel runtime."""
import os
import runpy
import sys
import tempfile
import zipfile


def main():
    if len(sys.argv) < 2:
        print("Usage: run_pyxapp.py <path/to/game.pyxapp | extracted_app_dir>")
        sys.exit(1)

    target = os.path.abspath(sys.argv[1])
    here = os.path.dirname(os.path.abspath(__file__))
    if here not in sys.path:
        sys.path.insert(0, here)
    build_dir = os.path.join(here, "build")
    if os.path.isdir(build_dir) and build_dir not in sys.path:
        sys.path.insert(0, build_dir)

    import pyxel

    tmp_ctx = None
    if os.path.isfile(target) and target.endswith(".pyxapp"):
        # Cache extracted pyxapp alongside or in tmp
        cache_dir = os.environ.get("PYXAPP_CACHE_DIR")
        if cache_dir:
            app_root = cache_dir
            stamp = os.path.join(app_root, ".extracted_ok")
            if not os.path.exists(stamp):
                os.makedirs(app_root, exist_ok=True)
                with zipfile.ZipFile(target, "r") as z:
                    z.extractall(app_root)
                with open(stamp, "w") as f:
                    f.write("ok\n")
        else:
            tmp_ctx = tempfile.TemporaryDirectory(prefix="pyxapp_")
            app_root = tmp_ctx.name
            with zipfile.ZipFile(target, "r") as z:
                z.extractall(app_root)
        app_dir = os.path.join(app_root, "app")
        if not os.path.isdir(app_dir):
            app_dir = app_root
    else:
        app_dir = target

    startup_file = os.path.join(app_dir, ".pyxapp_startup_script")
    if os.path.isfile(startup_file):
        with open(startup_file, "r", encoding="utf-8") as f:
            script_name = f.read().strip()
    else:
        script_name = "main.py"

    script_path = os.path.join(app_dir, script_name)
    os.chdir(app_dir)
    if app_dir not in sys.path:
        sys.path.insert(0, app_dir)

    while True:
        try:
            runpy.run_path(script_path, run_name="__main__")
            break
        except pyxel.ResetRequested:
            # Clear cached game modules and restart cleanly
            for mod_name in list(sys.modules.keys()):
                mod = sys.modules[mod_name]
                mf = getattr(mod, "__file__", None) or ""
                if mf.startswith(app_dir):
                    del sys.modules[mod_name]
            continue

    if tmp_ctx is not None:
        tmp_ctx.cleanup()


if __name__ == "__main__":
    main()
