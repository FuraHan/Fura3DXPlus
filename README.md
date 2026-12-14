# Fura3DXPlus

![Platform](https://img.shields.io/badge/Platform-Nintendo%20Switch%201-E60012?style=flat-square&logo=nintendoswitch&logoColor=white)
![License](https://img.shields.io/badge/License-MIT-blue?style=flat-square)
![Backend](https://img.shields.io/badge/Graphics-OpenGL%20ES%203.2%20(switch--mesa)-5586A4?style=flat-square)

**FuraHan's experimental feature fork of [Super3DX+](https://github.com/smolderyguest/Super3DXPlus) for research and educational purposes** — an unofficial **Nintendo Switch** (and Linux/PC) port of *Wangan Midnight Maximum Tune 3DX+*, built on top of Super3DX+ and [Re3DX+](NOTICE.md) using `devkitPro`, `libnx`, `SDL2`, and OpenGL ES (`switch-mesa`).

> [!IMPORTANT]
> - **No Copyrighted Assets Included:** This repository contains **source code and build tools only**. No ROMs, arcade dumps, or `menu.bin` files are provided. You must supply your own legal dump of *Wangan Midnight Maximum Tune 3DX+* (Export or Japan).
> - **Switch 1 Family Only:** Built exclusively for modded Nintendo Switch 1 consoles (**V1, V2, Lite, and OLED** running CFW). **Nintendo Switch 2 is not supported**—please do not open issues or beg for Switch 2 ports.

---

## Features

- **Up to Date with Super3DX+ v1.2.1:** Includes Gemballa Export support, neon night glow, fog/blur/FOV/mirror options, arcade camera shake, oncoming-lane traffic, stage effects, tail-lamp trails, Free Drive, Time Attack records, `VS_BUILD 174`, and audio/visual refinements.
- **Native 60 FPS Switch Performance:** Runs via OpenGL ES (`switch-mesa`) with Switch-tuned performance shims (`nxport.h`), an 8 MB physics stack, and safe Horizon OS DVFS clock boost via `clkrst` (`sys-clk` compatible, original clocks restored on exit).
- **Native Switch Controls & HD Rumble:** Physical Switch button labels (`A`/`B`/`X`/`Y`/`ZL`/`ZR`/`L`/`R`/`+`/`-`), rebindable buttons/axes, capacitive touch menu navigation, and `libnx` HD Rumble.
- **Dynamic SD Card Folders:** `Fura3DXPlus.nro` automatically locates `data/` and `save/` beside itself regardless of folder name (plus scans `sdmc:/switch/*/` as a fallback for emulators like Ryujinx).

### Exclusive Features in Fura3DXPlus

- **Local Split-Screen Multiplayer (2P / 3P / 4P) & Tabletop Face-to-Face Mode:** Couch split-screen Versus (`2P` side-by-side, `3P` Blur-style, `4P` 2×2) plus **Tabletop Mode** (`2P` vertical `±90°` face-to-face, `3P`/`4P` `180°` top-row flip) with per-seat resizable built-in touch controls, `TOUCH GAS: AUTO`, multi-touch pointer locking, lockstep multi-instance physics, full original arcade HUD per viewport, extended race distances up to **50 km**, always-available pause (including center `||` pause button in Tabletop), and post-race `RESTART` / `NEW RACE` / `EXIT`.
- **Android (`arm64-v8a`, Vulkan + AAudio) Support:** Integrated self-contained `--embed` APK builder in `setup.py` / `build.py` (no `adb` required, persistent keystore, `-ffp-contract=off` physics parity), multi-gamepad (`0..3`) with per-pad vibration, Android software keyboard dialog for Online Versus, and Tabletop defaults tailored for tablets and phones (e.g., Xiaomi Pad 7 3:2 & Poco X5 Pro 5G 20:9).
- **Tactical Battle AI & Single-Player `NPC VERSUS`:** Stabilized zero-lag Stanley + yaw-rate PD steering controller paired with a 5-layer tactical AI (`EASY`–`ACE`, randomized Smooth/Rough & Aggressive/Calm personalities, slipstream drafting, traffic weaving, and lane/pack diversity) — playable in full-screen 1P **NPC Versus** or mixed human/CPU split-screen (`0–4` humans).
- **Course-Accurate WMMT 3DX+ HP Meta Tuning:** AI racers tune around the real 3DX+ course HP meta (825 HP max / 34-pt Full Tune: Wangan/Kiba 825 HP, Ariake/Osaka/Hakone Up 760 HP, Hakone Down/Fukuoka 740 HP, C1 700–720 HP), scaling symmetrically from razor-exact on `ACE` (`±0`) to loose on `EASY` (`±5`), with a `680 HP` floor in Local Match.
- **Cross-Platform LAN & Online Versus (Switch ↔ PC / Android):** Direct Horizon OS BSD UDP (`bsd:u` + `nifm`) crossplay with **no `ldn_mitm` or Nintendo Switch Online required** (works even behind Atmosphere DNS MITM / Exosphere), featuring Switch + Linux subnet-directed LAN broadcasts, UPnP/NAT Horizon OS fixes, fast-PC vs. slow-Switch race-loading handshake sync, `PING`/`PONG` clock sync in `tools/vs_server.py`, DNS/`host:port` & dashed room-code parsing, and native Switch `swkbd` + desktop typing/`Ctrl+V` paste.
- **LAN / Online `AI DRIVER` Benchmark Mode:** Toggle `DRIVER: HUMAN / AI (EASY..ACE)` directly inside any LAN or Online lobby (or pass `MT3DX_VS_AI=1..5`) so AI drives your car with live rival tracking and 5 s speed/RTT/sync telemetry for hands-free cross-platform netcode benchmarking.
- **Native Switch Controller Pairing & Per-Player HD Rumble:** Console-adapted pad-only `1P–4P` mapping with Horizon OS's native **`PAIR CONTROLLERS`** (`hidLaShowControllerSupport`) grip/order applet in both Local Multi Setup and Options, plus independent per-player HD Rumble.
- **Unified Cross-Platform Setup, Shared `output/` Layout & Custom Switch Icon:** Single interactive/CLI builder (`./setup.sh`, `setup.bat`, `python3 setup.py`) that builds shared `output/data/` once without duplicating it per platform, with `--icon <image|default>` support keeping a trademark-free `"FDX"` default icon tracked in git while letting users embed a custom 256×256 Horizon-safe icon locally.
- **Standalone Fork Porting Guides (`docs/`):** Dedicated drop-in architecture & porting guides for every custom subsystem so features can be cleanly researched or incorporated into other Super3DX+ forks.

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
| [`docs/ANDROID.md`](docs/ANDROID.md) | Android `arm64-v8a` Vulkan/GLES3 APK pipeline (`--embed` & `--no-embed`), **Tabletop Face-to-Face** rotated FBO split-screen (`2P` `±90°`, `3P`/`4P` `180°`), resizable per-seat touch controls + `TOUCH GAS: AUTO`, 4-gamepad & multi-touch routing |
| [`docs/AI_NPC.md`](docs/AI_NPC.md) | 5-layer tactical AI (`ai.c`), zero-lag Stanley + yaw-rate PD controller (`car.c`), WMMT 3DX+ course HP meta & difficulty accuracy, pack diversity, `NPC VERSUS` |
| [`docs/CROSSPLATFORM_NET.md`](docs/CROSSPLATFORM_NET.md) | Switch ↔ PC/Android cross-platform LAN & Online over Horizon OS `bsd:u`/`nifm` (without `ldn_mitm`), UPnP `select(0)` & subnet broadcast fixes, `vs_server.py` `PING`/`PONG` sync, `swkbd`/DNS input |
| [`docs/CUSTOM_ASSETS_AND_SETUP.md`](docs/CUSTOM_ASSETS_AND_SETUP.md) | Unified `setup.py` & shared `output/` layout, default `FDX` + `--icon` custom Switch icon pipeline, `extrapack.py` baked disc art, Switch hardening (`clkrst`, `nxport.h`, `--wrap`), standalone bugfixes (B-398, junction arrows) |
| [`docs/DEKO3D_SWITCH.md`](docs/DEKO3D_SWITCH.md) | **Implemented & Hardware-Verified (Default Switch Backend):** Native Switch `deko3d` (`dkgl`) backend, `uam` `.dksh` shader pipeline (51/51 shaders), locked 60 FPS in 4P split-screen (`5.9–6.3 ms` draw vs `19.6–28.5 ms` Mesa) |
| [`docs/CAMERAS_AND_DLC.md`](docs/CAMERAS_AND_DLC.md) | **Implemented & Verified (`v1.1.0`–`v1.1.1`):** 8 Camera Modes (Dynamic Chase, Action, Mounted, Drift, FPV Drone, adaptive Hood + mirror), Stationary Cinematic Cam, global Camera Distance (`V`), `.fura-dlc` DLC Manager + PC file picker, Custom Music & multi-track DLC BGM (`.ogg`/`.flac`/`.mp3`/`.wav` native) |
| [`docs/EXPERIMENTAL_LAB.md`](docs/EXPERIMENTAL_LAB.md) | **Implemented (`v1.2.0`):** Sandboxed **Experimental Lab** Play hub mode (Split-Screen, 1P vs AI, Time Attack, Free Drive — no Story) with presets & sliders for Car Size, Traffic Size, Wall/Crash Speed Penalty, Power/Top Speed, Tire Grip, Game Speed, and Traffic toggle |
| [`docs/UI_REFERENCE.md`](docs/UI_REFERENCE.md) & [`docs/SWITCH.md`](docs/SWITCH.md) | Complete menu/UI developer reference and Nintendo Switch build/install guide |

---

### 📜 Credits & License
- **Fura3DXPlus:** FuraHan
- **Nintendo Switch Port (Super3DXPlus-NX / NSwitch3DX+):** Holymagi, FuraHan (dedicated Switch frontend, HD Rumble, `clkrst`, v1.2.1 sync, desktop-build-reusing Switch setup)
- **Upstream Projects (Super3DX+ & Re3DX+):** [smolderyguest](<https://github.com/smolderyguest/Super3DXPlus>), [Allannn-sudo](<https://github.com/Allannn-sudo>), & other contributors — see `NOTICE.md` for full attributions.
- **License:** Distributed under the **MIT License** — see `LICENSE` for details.
