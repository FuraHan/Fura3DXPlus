# Fura3DXPlus

![Platforms](https://img.shields.io/badge/Platforms-Linux%20%7C%20Windows%20%7C%20macOS%20%7C%20Switch%201%20%7C%20Android-2F80ED?style=flat-square)
![Release](https://img.shields.io/badge/Release-v1.5.0-brightgreen?style=flat-square)
![License](https://img.shields.io/badge/License-MIT-blue?style=flat-square)

**FuraHan's multi-platform experimental feature fork of [Super3DX+](https://github.com/smolderyguest/Super3DXPlus)** — an unofficial port of *Wangan Midnight Maximum Tune 3DX+* for **Linux, Windows, macOS, Nintendo Switch 1 (`deko3d`), and Android (`arm64-v8a` Vulkan)**, built on top of Super3DX+ (`v1.3.1`) and [Re3DX+](NOTICE.md).

> [!IMPORTANT]
> - **No Copyrighted Assets Included:** This repository contains **source code and build tools only**. No ROMs, arcade dumps, or `menu.bin` files are provided. You must supply your own legal dump of *Wangan Midnight Maximum Tune 3DX+* (Export or Japan).
> - **Nintendo Switch 1 Family Only:** The Switch target supports modded Nintendo Switch 1 consoles (**V1, V2, Lite, and OLED** running CFW via Title Takeover). **Nintendo Switch 2 is not supported.**

---

## Supported Platforms

| Platform | Graphics Backend | Highlights |
|---|---|---|
| **Linux / Windows / macOS** | OpenGL / GLES2 (`SDL2`) | Full keyboard + multi-gamepad + wheel/FFB, 2P–4P split-screen, native `.F3DLC` file picker, `ffmpeg` extended BGM formats |
| **Nintendo Switch 1** | Native **`deko3d`** (`dkgl`, default) + `--mesa` fallback | Locked **60 FPS** in 1P & 4P split-screen (`5.9 ms` draw), native `hidLaShowControllerSupport` pairing, per-player HD Rumble, `clkrst` DVFS boost, `zerotier-nx` dual-socket hosting |
| **Android (`arm64-v8a`)** | **Vulkan** (`vkgl.c`, default) + GLES3 fallback + **AAudio** | Standalone `--embed` APK (no `adb` needed), **Tabletop Face-to-Face** 2P–4P split-screen, 16-finger touch + `TOUCH GAS: AUTO`, 4 Bluetooth/USB gamepads |
| **PlayStation 3 / PSP** (experimental) | RSX / GU | Micro and Mini on PS3, Micro on PSP, from your own data. On a real PSP a race runs at 5 to 15 fps; PS3 waits for a test on a console: [`PS3_PSP.md`](docs/platforms/PS3_PSP.md) |
| **Web browser** (experimental) | WebGL 2 | Full, on a PC or a phone, from your own data kept on the device; versus for 2 to 4 players of the same host: [`experimental/web/`](experimental/web/README.md) |

---

## Features

- **Synced with Super3DX+ v1.3.2:** rival arrows on the minimap, Gemballa gull wing doors, STORY DIALOGUE option, bindable right stick, EXTRAS menu with a car viewer, lobby host hand-off with KICK / MAKE HOST and live ping, arcade race wheels, scrolling option pages, YACardEmu card import (`card-import.sh` / `.bat`), faster setup, on-device Android build in Termux ([`docs/ANDROID_ON_DEVICE.md`](docs/ANDROID_ON_DEVICE.md)), and `VS_BUILD 182`.

### Exclusive Features in Fura3DXPlus

- **Fura3DXPlus Lite & Setup GUI (`v1.3.1`):** a 100% vanilla Super3DX+ `v1.2.3` edition (`--edition lite`) that keeps every platform, graphics and netcode fix and installs side-by-side with Full, plus a one-click cross-platform Rust Setup GUI (`tools/setup_gui/`). See [`EDITIONS.md`](docs/features/EDITIONS.md).
- **Fura3DXPlus Mini and Micro (`v1.4.0`):** the full game with data a sixth of the size for old Android phones and TV boxes, made from your converted data with `tools/mini.py`. See [`EDITIONS.md`](docs/features/EDITIONS.md).
- **Open Free Roam & Custom `.F3DLC` Open-World Maps (`v1.3.0`):** Unchained Free Roam (no route-pick walls or reverse blocks, instant drive, gradual `0 → 15 km/h` reverse) plus loadable `.F3DLC` open-world maps (`WPK2` + `WCL2` spatial-hash collision) driven by **100% authentic `phys_rc.c` arcade car physics**, arcade `DLC MAPS` card carousel with multi-spawn & Day/Night selection, filterable `DLC MANAGER`, and `.obj`/`.glb`/Blender map packing tools.
- **Local Split-Screen Multiplayer (2P / 3P / 4P) & Tabletop Face-to-Face Mode:** Couch split-screen Versus (`2P` side-by-side, `3P` 2 top + 1 bottom, `4P` 2×2) plus **Tabletop Mode** (`2P` vertical `±90°` face-to-face, `3P`/`4P` `180°` top-row flip) with lockstep multi-instance physics, full arcade HUD per viewport (with per-slot blink timers), **per-player engine/gear-shift/turbo/panned FX audio** (`v1.2.1`), extended race distances up to **50 km**, always-available pause, and post-race `RESTART` / `NEW RACE` / `EXIT`.
- **Experimental Lab (`v1.2.0`):** Sandboxed pre-race physics & scale playground (Local Split-Screen, 1P vs AI, Time Attack, Free Drive — Story excluded, zero save/record pollution) with presets (`MICRO RC`, `GIANT CARS`, `NO PENALTY`, `HYPER SPEED`, `ICE DRIFT`, `SLOW-MO CHAOS`) and sliders for Car Size (`35%–225%`), Rival/Traffic Size, Camera Scale (`Scale With Car` vs `Fixed Normal`), Speed Penalty, Power/Top Speed, Tire Grip, Turning Sharpness (`50%–225%`), Game Speed, Traffic toggle, and proportionally scaled hitboxes, shadows, exhaust, tire marks, and lamps.
- **8 Camera Modes + Stationary Cinematic Cam (`v1.1.0`–`v1.1.1`):** `ARCADE CHASE`, `DYNAMIC CHASE` (`TIGHT`/`BALANCED`/`LOOSE`), NFS-style `ACTION CAM`, `MOUNTED CAM` (wide rear-boom), `DRIFT CAM`, `DRONE CAM` (FPV), adaptive `HOOD CAM` (with rearview mirror & tall-vehicle bounds), and `BUMPER CAM`, plus global `CAMERA DISTANCE` (`V` key) and 4-angle `Stationary Cinematic Cam` (`B` / `SELECT`).
- **Cross-Platform `.F3DLC` DLC System & Multi-Format Custom BGM:** Toggleable/uninstallable `.F3DLC` ZIP archives and unpacked `manifest.json` packs (`OPTIONS → DLC MANAGER`), native PC file picker, `CUSTOM MUSIC` (`bgm/` folder), and multi-track BGM DLC packs integrated into **BGM sound source** with native zero-dependency `.ogg`, `.flac`, `.mp3`, and `.wav` decoding across Switch, Android, and PC (plus `.m4a`/`.aac`/`.opus`/`.wma` via `ffmpeg` on PC).
- **CPU Drivers & Single-Player `NPC VERSUS`:** CPU cars with the real physics that search a path over the road ahead (walls, splits, traffic), as fast as the game's recorded ghosts at the top level. They attack, block and lean on you, each with its own style (cool or wild, smooth or rough) and level (`EASY` to `ACE`, or `RANDOM`). Play them alone in **NPC Versus** (from the Local Multi hub), mixed with humans in split-screen, or watch them in **spectator mode** and choose the car to follow.
- **Cross-Platform LAN & Online Versus (PC ↔ Switch ↔ Android):** Wire-compatible `VS_BUILD 182` UDP crossplay with no `ldn_mitm` or Nintendo Switch Online required, Switch `zerotier-nx` dual-socket hosting & `ztnx:ctl` IPC, `<save>/lan_peers.txt` unicast discovery, `vs_server.py` `PING`/`PONG` clock sync, native Switch `swkbd` / Android software keyboard / PC typing & `Ctrl+V` paste, and `AI DRIVER` lobby benchmark mode.
- **Unified Multi-Platform Setup & Shared `output/` Layout:** Single interactive/CLI builder (`./setup.sh`, `setup.bat`, `python3 setup.py`) that converts shared `output/data/` once and stages Linux, Windows, macOS, Switch `.nro`, and Android `.apk` outputs without duplicating game data.

---

## Requirements

- **Your own legal dump** of *Wangan Midnight Maximum Tune 3DX+* (`main` + `data/`, Export or Japan).
- **Host PC for building:** [Python 3.9+](https://www.python.org/downloads/) (portable `.super3dx/venv`, Zig for Windows cross-compile, and portable `devkitPro` on Linux x86_64 are fetched automatically by `setup.py`).
- **Target-specific notes:**
  - **Nintendo Switch 1:** Atmosphère CFW with **Title Takeover** (hold `R` while launching a title — Applet Mode is not supported).
  - **Android:** 64-bit `arm64-v8a` device with Vulkan 1.1+ (or OpenGL ES 3 fallback).

---

## Building from Source (Unified Multi-Platform Setup)

1. Clone this repository.
2. Run the unified setup script:
   - **Linux / macOS:** `./setup.sh`
   - **Windows:** Double-click **`setup.bat`** (or run `python setup.py`)
3. Choose an action from the menu (or pass CLI flags):
   - **1) Convert / update game data ONLY** → writes shared `output/data/` + generated C sources once.
   - **2) Build platform output(s) ONLY** → builds any combination of `linux`, `windows`, `macos`, `switch`, and `android` reusing `output/data/`.
   - **3) Do BOTH** → converts data and builds selected platforms.
   - **4) Check / install required tools** → verifies/installs `.super3dx/venv`, Zig, SDL2, `ffmpeg`, and portable `devkitPro`.
   - **5) Set / reset custom Switch icon** → optional local 256×256 icon override (`output/switch/custom_icon.jpg`).

CLI examples:
```bash
# Convert shared game data once
python3 setup.py --mode data /path/to/3dxplus_dump --gemballa /path/to/jp_dump

# Build Linux, Switch (.nro), and Android (.apk) reusing output/data/
python3 setup.py --mode build --platforms linux,switch,android
```

> [!WARNING]
> Always keep your built binary (`Fura3DXPlus`, `Fura3DXPlus.nro`, or `Fura3DXPlus.apk`) and `output/data/phys.img` from the **exact same build**. Mixing files from different builds causes `rc: bad address` crashes when entering a race.

---

## Running on Each Platform

- **Linux / Windows / macOS:** Launch directly from `output/linux/`, `output/windows/`, or `output/macos/` (automatically references shared `output/data/` and `output/save/`).
- **Nintendo Switch 1:** Copy `output/switch/Fura3DXPlus/Fura3DXPlus.nro` and `output/data/` to `sdmc:/switch/Fura3DXPlus/` (`Fura3DXPlus.nro` + `data/`), then launch via Homebrew Menu (**Title Takeover**). Full guide: [`docs/platforms/SWITCH.md`](docs/platforms/SWITCH.md).
- **Android:** Install `output/android/Fura3DXPlus.apk` (self-contained `--embed` APK, no `adb` needed) or use `--no-embed` with `output/data/` pushed to `/sdcard/Android/data/com.furahan.fura3dxplus/files/wmmt`. 32-bit devices / TV boxes: `--abi armv7` → `Fura3DXPlus-armv7.apk` (also runs on Android TV). Full guide: [`docs/platforms/ANDROID.md`](docs/platforms/ANDROID.md).

---

## Documentation (`docs/`)

Full index: [`docs/README.md`](docs/README.md). Each custom **Fura3DXPlus** subsystem has its own standalone architecture and fork-porting guide:

### Feature Guides (`docs/features/`)
| Guide | Covers |
|---|---|
| [`docs/features/EDITIONS.md`](docs/features/EDITIONS.md) | Full, Lite (`-DFURA_LITE`), Mini and Micro editions, small APK + data zip, and the Rust Setup GUI (`tools/setup_gui/`) |
| [`docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md) | Open Free Roam & custom `.F3DLC` open-world maps (`v1.3.0`): `WCL2` collision, NATIVE arcade `CMachine` on the map (experimental, `phys_rc` override hooks) or CLASSIC momentum projection, `DLC MAPS` carousel, `pack_custom_map.py` & Blender exporter |
| [`docs/features/LOCAL_MULTIPLAYER.md`](docs/features/LOCAL_MULTIPLAYER.md) | 2P/3P/4P split-screen architecture, per-player split-screen audio (`v1.2.1`), per-slot HUD & blink timers, Switch pad-only & controller pairing, handheld pacing fixes |
| [`docs/features/EXPERIMENTAL_LAB.md`](docs/features/EXPERIMENTAL_LAB.md) | Sandboxed **Experimental Lab** (`v1.2.0`): presets & sliders for Car/Traffic Size, Camera Scale, Speed Penalty, Power, Tire Grip, Turning, Game Speed, scaled hitboxes/shadows/effects/lamps |
| [`docs/features/CAMERA_MODES.md`](docs/features/CAMERA_MODES.md) | 8 Camera Modes (Dynamic Chase, Action, Mounted, Drift, FPV Drone, adaptive Hood + mirror), global Camera Distance (`V`), Stationary Cinematic Cam (`B` / `SELECT`), Free Cam from the pause menu (drone / orbit / follow, frozen or moving scene, AUTO drive), spectator mode |
| [`docs/features/REPLAY_SYSTEM.md`](docs/features/REPLAY_SYSTEM.md) | Replay (`v1.3.2`): a compact 30 Hz recording of a single-player race, watched from the pause menu's REPLAY pill with a timeline and the Free Cam's cameras (saved files planned) |
| [`docs/features/DLC_KIT.md`](docs/features/DLC_KIT.md) | **Built** (`v1.3.5`): Rust creator tools for `.F3DLC` packs (pack / validate / `.wpk` inspect & build CLI + a GUI with a 2D spawn and route editor); why tools and not a full editor |
| [`docs/features/CUSTOM_COURSES.md`](docs/features/CUSTOM_COURSES.md) | DLC courses (`v1.3.3`): custom routes on the stock cities (Tier A) and scratch-built tracks with gates, laps and splits (Tier B), `tools/pack_custom_course.py` |
| [`docs/features/DLC_SYSTEM.md`](docs/features/DLC_SYSTEM.md) | Cross-platform `.F3DLC` ZIP + unpacked `manifest.json` loader, `DLC MANAGER` UI, PC native file picker, `dlc_state.cfg` persistence |
| [`docs/features/CUSTOM_BGM.md`](docs/features/CUSTOM_BGM.md) | `CUSTOM MUSIC` (`bgm/` folder), multi-track DLC BGM packs, native `.ogg`/`.flac`/`.mp3`/`.wav` decoders (`dr_libs` + `stb_vorbis`) & PC `ffmpeg` pipe |
| [`docs/features/AI_NPC.md`](docs/features/AI_NPC.md) | CPU drivers (`ai.c`): path search over the road ahead, steering, attack and defence, levels and styles measured against the 3DX+ ghosts, power per course, `NPC VERSUS` |
| [`docs/features/CROSSPLATFORM_NET.md`](docs/features/CROSSPLATFORM_NET.md) | Switch ↔ PC/Android LAN & Online over Horizon OS `bsd:u`/`nifm`, `zerotier-nx` dual-socket hosting & `ztnx:ctl` IPC, UPnP & subnet broadcast fixes, `vs_server.py` sync |

### Platform & Reference Guides
| Guide | Covers |
|---|---|
| [`docs/platforms/UNIFIED_SETUP.md`](docs/platforms/UNIFIED_SETUP.md) | Unified `setup.py` / `setup.sh` / `setup.bat`, shared `output/` layout, portable toolchains |
| [`docs/platforms/SWITCH.md`](docs/platforms/SWITCH.md) | Nintendo Switch 1 build/install, controls, custom `--icon` pipeline, and Horizon OS runtime hardening (`clkrst`, `nxport.h`, `--wrap`) |
| [`docs/platforms/DEKO3D_SWITCH.md`](docs/platforms/DEKO3D_SWITCH.md) | Native Switch `deko3d` (`dkgl`) backend, `uam` `.dksh` shaders (51/51), locked 60 FPS 4P split-screen benchmarks |
| [`docs/platforms/ANDROID.md`](docs/platforms/ANDROID.md) | Android `arm64-v8a` Vulkan/GLES3 APK pipeline, **Tabletop Face-to-Face** split-screen, resizable touch controls + `TOUCH GAS: AUTO`, 4-gamepad routing |
| [`docs/platforms/PS3_PSP.md`](docs/platforms/PS3_PSP.md) | PlayStation 3 and PSP ports (`v1.4.1`, experimental): what works, build, install |
| [`docs/dev/MULTIPLATFORM_RULES.md`](docs/dev/MULTIPLATFORM_RULES.md) | PC vs handheld/console adaptation rules |
| [`docs/dev/UI_REFERENCE.md`](docs/dev/UI_REFERENCE.md) & [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) | Menu/UI developer reference (`pack_fura_discs.py` baked discs), engine architecture, and [upstream docs](docs/README.md) |
| [`docs/dev/OPTIMIZATION.md`](docs/dev/OPTIMIZATION.md) | Build-time & runtime optimization audit: implemented build speedups (parallel Switch `make`, `-MMD` header tracking, incremental Android objects), planned Switch `deko3d`/loader work, and proven non-wins |
| [`docs/fura/ROADMAP.md`](docs/fura/ROADMAP.md) | Fura3DXPlus roadmap: released milestones and upcoming phases with feasibility notes |

---

### Credits & License
- **Fura3DXPlus:** FuraHan
- **Nintendo Switch Port (Super3DXPlus-NX / NSwitch3DX+):** Holymagi, FuraHan
- **Upstream Projects (Super3DX+ & Re3DX+):** [smolderyguest](https://github.com/smolderyguest/Super3DXPlus), [Allannn-sudo](https://github.com/Allannn-sudo), & other contributors — see [`NOTICE.md`](NOTICE.md) for full attributions.
- **License:** Distributed under the **MIT License** — see [`LICENSE`](LICENSE) for details.
