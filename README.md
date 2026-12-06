# Fura3DXPlus

![Platform](https://img.shields.io/badge/Platform-Nintendo%20Switch%201-E60012?style=flat-square&logo=nintendoswitch&logoColor=white)
![License](https://img.shields.io/badge/License-MIT-blue?style=flat-square)
![Backend](https://img.shields.io/badge/Graphics-OpenGL%20ES%203.2%20(switch--mesa)-5586A4?style=flat-square)

An unofficial **Nintendo Switch** homebrew port of *Wangan Midnight Maximum Tune 3DX+*, built on top of [Super3DX+](https://github.com/smolderyguest/Super3DXPlus) and [Re3DX+](NOTICE.md) using `devkitPro`, `libnx`, `SDL2`, and OpenGL ES (`switch-mesa`).

> [!IMPORTANT]
> - **No Copyrighted Assets Included:** This repository contains **source code and build tools only**. No ROMs, arcade dumps, or `menu.bin` files are provided. You must supply your own legal dump of *Wangan Midnight Maximum Tune 3DX+* (Export or Japan).
> - **Switch 1 Family Only:** Built exclusively for modded Nintendo Switch 1 consoles (**V1, V2, Lite, and OLED** running CFW). **Nintendo Switch 2 is not supported**—please do not open issues or beg for Switch 2 ports.

---

## Features

- **Up to Date with Super3DX+ v1.2.1:** Includes Gemballa Export support, neon night glow, fog/blur/FOV/mirror options, arcade camera shake, oncoming-lane traffic, stage effects, tail-lamp trails, Free Drive, Time Attack records, `VS_BUILD 174`, and audio/visual refinements.
- **Tactical AI & Local Split-Screen (2P–4P + NPC Versus):** Full single-player NPC Versus and 2P/3P/4P split-screen Local Multiplayer with adjustable CPU difficulty (`EASY`–`ACE`), pure vs arcade boost, full arcade HUD per viewport, and native Switch pad-only multi-controller + OS pairing screen (`PAIR CONTROLLERS`).
- **Native 60 FPS Performance:** Runs via OpenGL ES (`switch-mesa`) with Switch-tuned performance shims, 8 MB physics stack, drift-free split-screen pacing, and safe Horizon OS DVFS clock boost via `clkrst` (`sys-clk` compatible, restored on exit).
- **Native Switch Controls & HD Rumble:** Physical Switch button labels (`A`/`B`/`X`/`Y`/`ZL`/`ZR`/`L`/`R`/`+`/`-`), rebindable buttons/axes, capacitive touch menu navigation, and per-player `libnx` HD Rumble.
- **Unified Cross-Platform Setup & Shared `output/` Layout:** One command (`./setup.sh` on Linux/macOS, `setup.bat` on Windows, or `python3 setup.py`) lets you convert/update `output/data/` once, build any platform (`output/linux/`, `output/windows/`, `output/macos/`, `output/switch/Fura3DXPlus/`) without duplicating `data/`, or do both — with automatic tool installation.
- **Dynamic SD Card Folders:** `Fura3DXPlus.nro` automatically locates `data/` and `save/` beside itself regardless of folder name (plus scans `sdmc:/switch/*/` as a fallback for emulators like Ryujinx).

---

## Requirements

### Nintendo Switch
- A modded **Nintendo Switch 1** (V1, V2, Lite, or OLED) running **Atmosphère** CFW.
- **Title Takeover (Full RAM Mode) is required:** Hold `R` while launching any installed game to open the Homebrew Menu. **Applet Mode is not supported.**

### PC (for Building from Source)
- [Python 3.9+](https://www.python.org/downloads/)
- [devkitPro](https://devkitpro.org/) with the following packages installed:
  - `switch-dev`
  - `switch-sdl2`
  - `switch-mesa`
  - `switch-glad`
  - `switch-zlib`
- Your own *Wangan Midnight Maximum Tune 3DX+* arcade dump (containing the `main` binary and `data/` folder).

---

## Building from Source (Unified Setup)

1. Clone or download this repository.
2. Run the unified setup command for your OS:
   - **Linux / macOS:** `./setup.sh`
   - **Windows:** Double-click **`setup.bat`** (or run `python setup.py`)
3. Inside the menu (or via CLI flags), choose:
   - **1) Convert / update game data ONLY** → writes shared `output/data/` + generated C sources once.
   - **2) Build platform output(s) ONLY** → builds Linux, Windows, macOS, and/or Nintendo Switch `.nro` into `output/<platform>/` without duplicating `output/data/`.
   - **3) Do BOTH** → converts/updates `output/data/` and builds all chosen platforms.
   - **4) Check / install required tools** → automatically downloads/checks `.super3dx/venv`, Zig, SDL2, `ffmpeg`, and portable `devkitPro`.

CLI examples:
```bash
python3 setup.py --mode build --platforms linux,switch
python3 setup.py --mode data /path/to/3dxplus_dump --gemballa /path/to/jp_dump
```

> [!WARNING]
> Always keep `Fura3DXPlus.nro` and `output/data/phys.img` from the **exact same build**. Mixing files from different builds will cause `rc: bad address` crashes when entering a race.

---

## Installation on Switch

Copy `output/switch/Fura3DXPlus/Fura3DXPlus.nro` and the shared `output/data/` folder to your Nintendo Switch SD card so the layout matches:

```text
sdmc:/
└── switch/
    └── Fura3DXPlus/
        ├── Fura3DXPlus.nro
        └── data/
            ├── menu.bin
            ├── phys.img
            └── (converted game assets...)
```

1. Boot into **Atmosphère**.
2. Open the Homebrew Menu via **Title Takeover** (hold `R` while launching any installed title).
3. Launch **Fura3DXPlus**.

---

## Feature & Fork Porting Documentation

Each custom **Fura3DXPlus** subsystem has its own standalone architecture and porting guide under `docs/` so individual features can be understood or incorporated into other Super3DX+ forks:

| Guide | Covers |
|---|---|
| [`docs/LOCAL_MULTIPLAYER.md`](docs/LOCAL_MULTIPLAYER.md) | 2P/3P/4P split-screen architecture (`car_sim_select`, `hud_set_slot`), arcade flow, Switch pad-only & native controller pairing (`hidLaShowControllerSupport`), handheld pacing fixes |
| [`docs/AI_NPC.md`](docs/AI_NPC.md) | 5-layer tactical AI (`ai.c`), zero-lag Stanley + yaw-rate PD controller (`car.c`), WMMT 3DX+ course HP meta & difficulty accuracy, pack diversity, `NPC VERSUS` |
| [`docs/CROSSPLATFORM_NET.md`](docs/CROSSPLATFORM_NET.md) | Switch ↔ PC/Android cross-platform LAN & Online over Horizon OS `bsd:u`/`nifm` (without `ldn_mitm`), UPnP `select(0)` & subnet broadcast fixes, `vs_server.py` `PING`/`PONG` sync, `swkbd`/DNS input |
| [`docs/CUSTOM_ASSETS_AND_SETUP.md`](docs/CUSTOM_ASSETS_AND_SETUP.md) | Unified `setup.py` & shared `output/` layout, default `FDX` + `--icon` custom Switch icon pipeline, `extrapack.py` baked disc art, Switch hardening (`clkrst`, `nxport.h`, `--wrap`), standalone bugfixes (B-398, junction arrows) |
| [`docs/UI_REFERENCE.md`](docs/UI_REFERENCE.md) & [`docs/SWITCH.md`](docs/SWITCH.md) | Complete menu/UI developer reference and Nintendo Switch build/install guide |

---

### 📜 Credits & License
- **Fura3DXPlus:** FuraHan
- **Nintendo Switch Port (Super3DXPlus-NX / NSwitch3DX+):** Holymagi, FuraHan (dedicated Switch frontend, HD Rumble, `clkrst`, v1.2.1 sync, desktop-build-reusing Switch setup)
- **Upstream Projects (Super3DX+ & Re3DX+):** [smolderyguest](<https://github.com/smolderyguest/Super3DXPlus>), [Allannn-sudo](<https://github.com/Allannn-sudo>), & other contributors — see `NOTICE.md` for full attributions.
- **License:** Distributed under the **MIT License** — see `LICENSE` for details.
