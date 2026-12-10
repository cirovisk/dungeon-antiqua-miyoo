# Dungeon Antiqua 1 & 2 — Miyoo Mini / Mini Plus (OnionOS) Port

A lightweight native C + Python 3.12 **Pyxel** runtime for running **Dungeon Antiqua** and **Dungeon Antiqua 2** on the **Miyoo Mini / Miyoo Mini Plus** (OnionOS) — **Bring Your Own Data (BYOD)**.

> **Legal Notice:** This repository contains **no copyrighted game files, assets, or binaries from the original games**. You must supply your own legally purchased `dungeon-antiqua.pyxapp` and/or `dungeon-antiqua2.pyxapp` from Steam.

## Features
- Native ARMv7 (`glibc <= 2.28`) C extension (`_pyxel_native.so`) implementing the Pyxel 2D API used by both games:
  - 256×240 indexed-palette renderer (`blt`, `rect`, `line`, `pal`, 4×4 Bayer `dither`, `camera`, zero-copy `data_ptr()`)
  - Fast C BDF bitmap font renderer (supports Japanese, English, and Chinese `.bdf` fonts)
  - 4-channel chiptune synthesizer + streaming OGG Vorbis (`stb_vorbis`) audio via OnionOS FIFO (`KillAudioserver=0`)
  - Direct `/dev/fb0` 640×480 BGRA 180°-rotated presenter (crisp 2× integer scaling to 512×480)
  - Direct `/dev/input/event0` Miyoo Mini controls
- Shared minimal ARMv7 Python 3.12 runtime (`PyxelRuntime/`) — runs both games from a single ~18 MB footprint.

## Installation (BYOD)
1. Enable **Ports Collection** in OnionOS (`Apps → Package Manager`).
2. Download `dungeon-antiqua-1-2-miyoo-byod.zip` from **Releases** and extract the `Roms/` folder to the root of your Miyoo Mini SD card.
3. Copy your own game files from Steam:
   - `dungeon-antiqua.pyxapp` → `Roms/PORTS/Games/DungeonAntiqua/`
   - `dungeon-antiqua2.pyxapp` → `Roms/PORTS/Games/DungeonAntiqua2/`
4. Launch from **Games → Ports → RPG**.

## Controls (Miyoo Mini)
| Button | Action |
| :--- | :--- |
| **D-Pad** | Move / Navigate |
| **A / B** | Confirm / Cancel |
| **X / Y** | Menu / Help (Hold Y 2s to reset in DA1) |
| **L1 / R1** | Shoulder actions |
| **Start** | Start / Pause |
| **Menu + Select** | Exit cleanly back to OnionOS |

## Building from Source
- **Desktop Linux (SDL2):**
  ```bash
  gcc -O2 -shared -fPIC src/pyxel_native.c -o build/_pyxel_native.so $(pkg-config --cflags --libs python3 sdl2) -lm -lpthread
  python3 run_pyxapp.py /path/to/dungeon-antiqua.pyxapp
  ```
- **Miyoo Mini ARMv7 (glibc 2.28):**
  Run `./build_miyoo.sh` (uses Arm GNU-A 8.2 `arm-linux-gnueabihf-gcc`, `zlib 1.3.1`, and `Python 3.12.8`).

## License
MIT License. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
