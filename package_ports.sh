#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
REL="$ROOT/release"
PORTS="$REL/Roms/PORTS"

rm -rf "$REL"
mkdir -p "$PORTS/Games/PyxelRuntime" \
         "$PORTS/Games/DungeonAntiqua/save" \
         "$PORTS/Games/DungeonAntiqua2/save" \
         "$PORTS/Shortcuts/RPG"

# 1. Copy shared ARMv7 Python 3.12 runtime (dereference/remove symlinks for FAT32)
mkdir -p "$PORTS/Games/PyxelRuntime/python3/bin" \
         "$PORTS/Games/PyxelRuntime/python3/lib"
cp -L "$ROOT/dist_arm/python3/bin/python3.12" "$PORTS/Games/PyxelRuntime/python3/bin/python3.12"
cp -rL "$ROOT/dist_arm/python3/lib/python3.12" "$PORTS/Games/PyxelRuntime/python3/lib/python3.12"
# Remove any symlinks if any slipped in
find "$PORTS/Games/PyxelRuntime" -type l -delete

# 2. Copy native _pyxel_native.so, pyxel wrapper, and launcher
cp "$ROOT/dist_arm/_pyxel_native.so" "$PORTS/Games/PyxelRuntime/_pyxel_native.so"
cp -r "$ROOT/pyxel" "$PORTS/Games/PyxelRuntime/pyxel"
rm -rf "$PORTS/Games/PyxelRuntime/pyxel/__pycache__"
cp "$ROOT/run_pyxapp.py" "$PORTS/Games/PyxelRuntime/run_pyxapp.py"

# 3. Create launch.sh for Dungeon Antiqua 1
cat > "$PORTS/Games/DungeonAntiqua/launch.sh" <<'EOF'
#!/bin/sh
GAME_DIR="$(cd "$(dirname "$0")" && pwd)"
RUNTIME_DIR="$(cd "$GAME_DIR/../PyxelRuntime" && pwd)"

export HOME="$GAME_DIR/save"
export PYTHONHOME="$RUNTIME_DIR/python3"
export PYTHONPATH="$RUNTIME_DIR"
export PYTHONDONTWRITEBYTECODE=1
export PYXAPP_CACHE_DIR="$GAME_DIR/cache"

if [ -f /mnt/SDCARD/.tmp_update/lib/libpadsp.so ]; then
    export LD_PRELOAD="/mnt/SDCARD/.tmp_update/lib/libpadsp.so${LD_PRELOAD:+:$LD_PRELOAD}"
elif [ -f /customer/lib/libpadsp.so ]; then
    export LD_PRELOAD="/customer/lib/libpadsp.so${LD_PRELOAD:+:$LD_PRELOAD}"
fi

mkdir -p "$HOME" "$PYXAPP_CACHE_DIR"

exec "$RUNTIME_DIR/python3/bin/python3.12" \
     "$RUNTIME_DIR/run_pyxapp.py" \
     "$GAME_DIR/dungeon-antiqua.pyxapp" \
     >"$GAME_DIR/launch.log" 2>&1
EOF
chmod +x "$PORTS/Games/DungeonAntiqua/launch.sh"

cat > "$PORTS/Games/DungeonAntiqua/COPY_GAME_FILES_HERE.txt" <<'EOF'
Copy your own dungeon-antiqua.pyxapp from Steam into this folder.
Controls on Miyoo Mini:
  D-Pad      : Move / Navigate
  A / B      : Confirm / Cancel
  X / Y      : Menu / Help (Hold Y 2s to reset)
  L1 / R1    : Shoulder actions
  Start      : Start
  Menu+Select: Exit cleanly back to OnionOS
EOF

# 4. Create launch.sh for Dungeon Antiqua 2
cat > "$PORTS/Games/DungeonAntiqua2/launch.sh" <<'EOF'
#!/bin/sh
GAME_DIR="$(cd "$(dirname "$0")" && pwd)"
RUNTIME_DIR="$(cd "$GAME_DIR/../PyxelRuntime" && pwd)"

export HOME="$GAME_DIR/save"
export PYTHONHOME="$RUNTIME_DIR/python3"
export PYTHONPATH="$RUNTIME_DIR"
export PYTHONDONTWRITEBYTECODE=1
export PYXAPP_CACHE_DIR="$GAME_DIR/cache"

if [ -f /mnt/SDCARD/.tmp_update/lib/libpadsp.so ]; then
    export LD_PRELOAD="/mnt/SDCARD/.tmp_update/lib/libpadsp.so${LD_PRELOAD:+:$LD_PRELOAD}"
elif [ -f /customer/lib/libpadsp.so ]; then
    export LD_PRELOAD="/customer/lib/libpadsp.so${LD_PRELOAD:+:$LD_PRELOAD}"
fi

mkdir -p "$HOME" "$PYXAPP_CACHE_DIR"

exec "$RUNTIME_DIR/python3/bin/python3.12" \
     "$RUNTIME_DIR/run_pyxapp.py" \
     "$GAME_DIR/dungeon-antiqua2.pyxapp" \
     >"$GAME_DIR/launch.log" 2>&1
EOF
chmod +x "$PORTS/Games/DungeonAntiqua2/launch.sh"

cat > "$PORTS/Games/DungeonAntiqua2/COPY_GAME_FILES_HERE.txt" <<'EOF'
Copy your own dungeon-antiqua2.pyxapp from Steam into this folder.
Controls on Miyoo Mini:
  D-Pad      : Move / Navigate
  A / B      : Confirm / Cancel
  X / Y      : Menu / Sub-action
  L1 / R1    : Shoulder actions
  Start      : Start / Pause
  Menu+Select: Exit cleanly back to OnionOS
EOF

# 5. OnionOS .port shortcuts
cat > "$PORTS/Shortcuts/RPG/Dungeon Antiqua.port" <<'EOF'
#!/bin/sh
GameName="Dungeon Antiqua"
GameDir="DungeonAntiqua"
GameExecutable="launch.sh"
GameDataFile="dungeon-antiqua.pyxapp"
KillAudioserver=0
PerformanceMode=1
Arguments=""
/mnt/SDCARD/Emu/PORTS/launch_standalone.sh "$GameName" "$GameDir" "$GameExecutable" "$Arguments" "$GameDataFile" "$KillAudioserver" "$PerformanceMode"
EOF

cat > "$PORTS/Shortcuts/RPG/Dungeon Antiqua 2.port" <<'EOF'
#!/bin/sh
GameName="Dungeon Antiqua 2"
GameDir="DungeonAntiqua2"
GameExecutable="launch.sh"
GameDataFile="dungeon-antiqua2.pyxapp"
KillAudioserver=0
PerformanceMode=1
Arguments=""
/mnt/SDCARD/Emu/PORTS/launch_standalone.sh "$GameName" "$GameDir" "$GameExecutable" "$Arguments" "$GameDataFile" "$KillAudioserver" "$PerformanceMode"
EOF
chmod +x "$PORTS/Shortcuts/RPG/Dungeon Antiqua.port" "$PORTS/Shortcuts/RPG/Dungeon Antiqua 2.port"

# 6. Automated release hygiene checks (ARM ELF, no symlinks, LF endings, no copyrighted .pyxapp)
python3 - "$REL" <<'PY'
import os, re, struct, subprocess, sys
rel = sys.argv[1]
elf_count = 0
for root, dirs, files in os.walk(rel):
    for f in files:
        p = os.path.join(root, f)
        assert not os.path.islink(p), f"Symlink found (FAT32 unsafe): {p}"
        assert not f.endswith(".pyxapp"), f"Owned game file leaked in BYOD release: {p}"
        if f.endswith((".sh", ".port")):
            data = open(p, "rb").read()
            assert b"\r\n" not in data, f"CRLF found in {p}"
        with open(p, "rb") as fp:
            hdr = fp.read(52)
        if len(hdr) == 52 and hdr[:4] == b"\x7fELF":
            elf_count += 1
            _, machine = struct.unpack_from("<HH", hdr, 16)
            flags = struct.unpack_from("<I", hdr, 36)[0]
            assert machine == 40 and (flags & 0x400), f"Non-ARM-hf ELF: {p}"
            out = subprocess.check_output(["readelf", "--version-info", p], text=True)
            vers = [tuple(map(int, m.split("."))) for m in re.findall(r"GLIBC_(\d+\.\d+(?:\.\d+)?)", out)]
            assert all(v <= (2, 28) for v in vers), f"GLIBC > 2.28 in {p}: {max(vers)}"
print(f"RELEASE VERIFIED: {elf_count} ARMv7 hard-float ELFs (all <= glibc 2.28), 0 symlinks, LF clean, BYOD clean.")
PY
du -sh "$PORTS"
