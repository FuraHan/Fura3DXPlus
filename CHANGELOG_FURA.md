# Fura3DXPlus Changelog

All notable changes and features specific to **Fura3DXPlus** (forked from [Super3DX+](CHANGELOG.md)).
For upstream Super3DX+ changes, see [`CHANGELOG.md`](CHANGELOG.md).

---

## v1.1.0 (2026-12-14)

### Nintendo Switch Native `deko3d` Backend (`dkgl`)
- **Promoted `deko3d` (`dkgl`) to the default Nintendo Switch graphics backend** (`USE_DEKO3D ?= 1`, with `--mesa` compile-time developer fallback).
- Precompiled all **51/51** `.dksh` Maxwell GPU shaders via devkitPro `uam` (`tools/vkglsl.py dksh`), reducing NRO size by ~5 MB (omitting `switch-mesa`).
- **Real Switch hardware benchmarks (720p):**
  - **1P C1:** `1.72 ms` draw time (**7.7× faster** than Mesa's `13.20 ms`), locked `60.0 FPS` (`59.7 FPS` 1% low, 0 hitches).
  - **4P Split-Screen (Wangan):** `5.93–6.34 ms` draw time, **locked `60.0 FPS`** (`59.8 FPS` 1% low) vs Mesa's `30–42.5 FPS`.
- Added a **2-frame deferred coalescing free-list allocator** for image and buffer slabs (`platform/switch/dkgl.c`) so Story Mode course/time-of-day switches and long multi-race sessions reclaim VRAM cleanly without hitting slab limits.
- Fixed RGB565 R/B hardware swizzle, color renderbuffer attachments, mid-frame ring flush draw-state loss, and offscreen RGBA8 blur targets on `deko3d`.
- Added standalone Switch benchmark/debug client (`Fura3DXPlus-debug.nro`, distinct Title ID `0100F4A03D00DB00`, 180°-flipped icon) and `tools/compare_switch_perf.py`.

### Custom Camera Modes & Global Camera Distance
- Added **Dynamic Chase Cam** (`CAR_VIEW_CHASE`) with velocity-trailing critically-damped spring physics and **`CHASE CAM FEEL`** (`TIGHT` / `BALANCED` / `LOOSE`).
- Added experimental Need for Speed–style **Action Cam** (`CAR_VIEW_ACTION`) with low aggressive stance, acceleration/speed pullback + FOV kick, lateral cornering swing, subtle Dutch-angle horizon roll (`±4.4°`), and high-speed micro-rumble.
- Added **Hood Cam** (`CAR_VIEW_HOOD`) with the full arcade rearview mirror (`GetInfoCarMirror`) and automatic per-car 3D mesh height adaptation (`sync_hood_bounds()`) so tall cab-over vans like the **HIACE** mount cleanly above the roof brow without clipping.
- Added global **`CAMERA DISTANCE`** (`NEAR (ARCADE)` / `MEDIUM` / `FAR` / `HIGH`) applying to **Original Arcade Chase**, **Dynamic Chase**, and **Action Cam**, plus keyboard **`V`** to cycle distance live in-race with a toast.
- Fixed 4P split-screen car/shadow visibility across all new camera modes.

### Cross-Platform DLC System & Multi-Format Custom BGM
- Added **DLC Manager** (`OPTIONS → DLC MANAGER`, `src/dlc.h` / `src/dlc.c`) supporting auto-extracted `.fura-dlc` ZIP archives (`zlib`) and unpacked pack folders (`manifest.json`), with persistent ON/OFF toggling (`dlc_state.cfg`) and double-confirm uninstall.
- Added native **PC DLC File Picker** (`IMPORT .FURA-DLC FILE` via `zenity`/`kdialog` on Linux, `GetOpenFileNameA` on Windows, `osascript` on macOS; cleanly hidden on Switch).
- Added **`CUSTOM MUSIC`** (`bgm/` folder) and **multi-track DLC Music Packs** directly into **`Meter & BGM` → `BGM sound source`** (`MENU_CARDSET`) with horizontal `<` / `>` scrolling and arcade-identical **`VIEW CHANGE`** track cycling (`RANDOM` → exact tracks with live preview → `NO BGM`) across Time Attack, Story, and Free Drive.
- Added native zero-dependency **`.flac`** (`dr_flac`), **`.mp3`** (`dr_mp3`), and **`.wav`** decoding alongside **`.ogg`** (`stb_vorbis`) on **Nintendo Switch, Android, and PC**, plus **`ffmpeg` pipe decoding** for `.m4a`/`.aac`/`.opus`/`.wma` on desktop PC.
- Persisted selected BGM sound source by stable pack ID (`cbgmid`) and last track (`lastbgm`) across reboots, falling back cleanly if a pack/file is removed.

### Android & Setup Fixes
- Fixed Android Vulkan (`vkgl.c`) car paint reflection static flashes by guarding illegal scaled `vkCmdResolveImage` blits and clearing newly created `senv`/`blur` FBOs.
- Fixed `setup.sh` / `setup.bat` / `setup.py` venv reuse, Android `--no-embed` detection, and interactive platform prompts.
- Added [`ROADMAP.md`](ROADMAP.md), [`docs/DEKO3D_SWITCH.md`](docs/DEKO3D_SWITCH.md), and [`docs/CAMERAS_AND_DLC.md`](docs/CAMERAS_AND_DLC.md).

---

## v1.0.0

- **Synced with Upstream Super3DX+ v1.2.3 (`8172c69`):** Async pipe-threaded log writer, smooth roof/bumper view with preserved 60 Hz shake, VPN LAN broadcast/reply, per-car aero paint in Versus fly-in, double-Esc / Android Back quit confirmation, right-click BACK, `SPEED CAMERA FLASH`, Free Drive lobby distance restore, Outrun `TOTAL TIME` + Yuuji's white R33 + whole JP cut-in lines, Story Ch. 14 ending accuracy, Gemballa Export support, `NEON GLOW`, 4 extra Time Attack courses, and `VS_BUILD 174`.
- **Nintendo Switch Port (`platform/switch/`):** Dedicated Horizon OS frontend (`Fura3DXPlus.nro`, Title ID `0100F4A03D000000`), 8 MB main-thread stack, `clkrst` DVFS boost, native HD Rumble, `hidLaShowControllerSupport` controller pairing, `sdmc:/switch/Fura3DXPlus/` isolation, and safe `.tmp` save recovery.
- **2P–4P Local Split-Screen & Tactical AI (`NPC VERSUS` + CPU Seats):** Independent per-player car/tuning/HUD viewports, 3–50 km races, always-available 1P pause, and Story-NPC-caliber AI with traffic-gap planning and stuck recovery.
- **Android Tabletop & Multi-Pad Support (`platform/android/`):** 16-finger touch Tabletop 2P/3P/4P split-screen, 4 simultaneous Bluetooth/USB gamepads, native Android keyboard dialog for Online Versus, and `arm64-v8a` Vulkan APK builder.
- **Switch `zerotier-nx` Dual-Socket Hosting & Cross-Platform Versus (`src/net.c`, `src/vs_host.c`):** Native `ztnx:ctl` IPC + dual-socket hosting on Switch, `<save>/lan_peers.txt` unicast discovery, and `yt::CBranch` Versus route-pick junction deadlock fix.
- **Unified Setup & Shared Data Layout (`setup.sh`, `setup.bat`, `setup.py`):** Single shared `output/data/` reused across Linux, Windows, macOS, Switch, and Android builds.
