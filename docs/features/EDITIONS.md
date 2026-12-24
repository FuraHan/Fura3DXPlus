# Editions (Full, Lite, Mini, Micro) and the Setup GUI

**Status:** **Implemented & Verified** (`v1.4.0`).

| Edition | Code | Data | Platforms | Android app id | Build |
|---|---|---|---|---|---|
| **Full** | all features | `output/data` | all | `com.furahan.fura3dxplus` | default |
| **Lite** | `-DFURA_LITE` | `output/data` | all | `….lite` | `--lite` / `--edition lite` |
| **Mini** | Full's | `output/mini/data` | Android | `….mini` | `build.py android --mini` / `--edition mini` |
| **Micro** | Lite's | `output/mini/data` | Android | `….micro` | `build.py android --micro` / `--edition micro` |

All four install side by side; each app has its own save (move it with **GAMEPLAY > SAVE DATA** export / import). Lite, Mini and Micro icons carry a corner ribbon (`tools/edition_ribbon.py`), on Android (launcher icon and TV banner) and the Lite Switch NRO (`output/lite/switch/lite_icon.jpg`), over the default art or a custom icon.

## 1. Lite (`-DFURA_LITE`)

**Fura3DXPlus Lite** is a 100% vanilla **Super3DX+ v1.2.3** build flavor compiled directly from the same repository via `-DFURA_LITE`. It keeps **every** hardware port, graphics backend, stability fix, and crossplay/ZeroTier networking fix while excluding all custom modes, cameras, Lab, Open Free Roam, Custom Maps, AI/Split-Screen, Custom BGM, and `.F3DLC` DLC systems.

#### Feature Boundary

| Included in **Lite** | Excluded in **Lite** (Full-Only) |
|---|---|
| Upstream **Super3DX+ v1.2.3** (Story, TA, 10-Outrun, LAN/Online VS, Free Drive, Gemballa, Neon Glow, Roof/Bumper smooth cam + 60 Hz shake, async log) | **Experimental Lab** (`MENU_LAB`, `lab_cfg`) |
| **Nintendo Switch 1 `deko3d` (`dkgl`)** + coalescing VRAM allocator + `clkrst` boost + HD Rumble + **`PAIR CONTROLLERS`** + safe `.tmp` saves | **Open Free Roam & Custom `.F3DLC` Maps** (`MENU_FREEROAM`, `src/collide.c`, `car_cmap_*`) |
| **Android `arm64-v8a` Vulkan** (`vkgl.c` reflection flash fix) + GLES3 + AAudio + native software keyboard + `--embed` / `--no-embed` APK builder *(upstream vanilla touch controls)* | **DLC System & Custom BGM** (`MENU_DLC`, `src/dlc.c`, `CUSTOM MUSIC`, DLC BGM packs) |
| **Cross-Platform Netcode & ZeroTier Fixes:** Switch `zerotier-nx` dual-socket hosting + `ztnx:ctl` IPC, `lan_peers.txt`, `yt::CBranch` deadlock fix, `vs_server.py` sync, PC IP typing/`Ctrl+V` | **Local Split-Screen (2P–4P), Android Tabletop, & Tactical AI** (`MENU_LOCAL_SETUP`, `MENU_NPC_VS`, `VS_AI`, `src/ai.c`) |
| **Shared `output/data/`** (zero reconversion; reuses Full's cached `phys_rc.o` for ~5–10s rebuilds!) | **Custom Cameras** (`Hood`, `Dynamic Chase`, `Action`, `Mounted`, `Drift`, `Drone`), `CAMERA DISTANCE` (`V`), `Stationary Cinematic Cam` (`B`/`SELECT`) |

#### Side-by-Side Install Identity (Coexists Cleanly with Full)

| Platform | Full | Lite |
|---|---|---|
| **Staged Output Dir** | `output/{linux,windows,macos,switch,android}/` | `output/lite/{linux,windows,macos,switch,android}/` |
| **Desktop Executable** | `Fura3DXPlus` / `Fura3DXPlus.exe` | `Fura3DXPlusLite` / `Fura3DXPlusLite.exe` |
| **Switch Binary & Folder** | `sdmc:/switch/Fura3DXPlus/Fura3DXPlus.nro` | `sdmc:/switch/Fura3DXPlusLite/Fura3DXPlusLite.nro` |
| **Switch Title ID (NACP)** | `0100F4A03D000000` | `0100F4A03D000001` |
| **Android Package ID** | `com.furahan.fura3dxplus` | `com.furahan.fura3dxplus.lite` |

#### Building Lite via CLI

```bash
# Build Lite for all host-available platforms (reusing shared output/data/ and cached phys_rc.o)
python3 setup.py --mode build --edition lite --platforms linux,windows,switch,android --no-embed -y

# Individual build.py commands
python3 build.py exe --target linux --lite && python3 build.py package --target linux --lite
python3 build.py switch --lite
python3 build.py android --lite --no-embed
```

## 2. Mini and Micro (smaller data for old phones and TV boxes)

Mini is the full game with a smaller copy of its data, made from the converted `output/data/`: no arcade dump, no reconversion. Micro is Lite's code with the same data. Micro saves no space over Mini (the native library is about 0.4 MB smaller): pick it for the vanilla feature set.

### What is cut

| Part | How | Lossy | Turn off |
|---|---|---|---|
| `.wpk` packs (cities, cars, wheels, characters) | 64 KB zlib blocks (`WPZ1`) | no | |
| `menu.bin`, `menu_extra.bin` | sprites and the animation table zlib-packed | no | |
| `meters.bin` (car dials) | each dial zlib-packed (`WMZ2`) | no | |
| City buildings (`--scenery none`) | the building layers (chunk groups 1 and 2) and the textures only they use; road, walls, bridges, trees and tunnels stay. Other scenery textures at half size. Hakone has no building layer | yes | `--scenery half` or `full` |
| Night city maps | left out: night races use the day map under the night sky | yes | `--night` |
| Road, wall and asphalt textures, and the 32-bit ones (stone walls, fences, shadows), in the cities (`--roads half`) | half size; lane lines and guard rails stay | yes | `--roads full` |
| Car and wheel textures (`--cars half`) | half size; number plates stay | yes | `--cars full` |
| Music (`--bgm-kbps 64`) | re-encoded `.ogg`, same length | yes | `--bgm-kbps 0` |
| Attract and tutorial videos | left out; the game skips them | yes | `--movies` |
| Ghost Battle starters (`--ghosts 20`) | 20 kept per area (160 of 1223) | yes | `--ghosts 0` |
| `.m4a` twins of the `.ogg` music, arcade leftovers, logs | left out | no | |

Faces, menus and text are never downscaled.

| | Full | Mini / Micro (defaults) |
|---|---|---|
| Data folder | 3232 MB | 507 MB |
| Data zip | 1192 MB | about 503 MB |
| APK with the data inside | 1213 MB | 541 MB |

An app with the data inside keeps the APK and unpacks the data on the device.

### Build

```bash
.super3dx/venv/bin/python tools/mini.py                  # output/data -> output/mini/data
.super3dx/venv/bin/python tools/mini.py --check          # round trip against output/data
python3 build.py android --mini                          # output/android/Fura3DXPlus-Mini.apk
build/linux/Fura3DXPlus output/mini/data --save /tmp/s   # try it on a PC (no Mini binary)
```

Options of `tools/mini.py`: `--src`, `--out`, `--scenery none|half|full`, `--cars half|full`, `--roads half|full`, `--movies`, `--night`, `--ghosts N`, `--bgm-kbps N` (needs `ffmpeg`), `--jobs N`, `--check`. Halving textures needs `numpy`. Run `--check` with the same options as the build.

A second run redoes only the files whose source or options changed (`output/mini/data/mini.json`). Unchanged files are **copies**, not links, so editing the Mini folder never touches `output/data/`. After the data is converted again, run `tools/mini.py` again before building the APK.

`setup.py --mode build --edition mini|micro --platforms android [--no-embed]` takes the same options, runs `tools/mini.py` and then builds the APK. A game run on a data folder without `--save` leaves its save and log there; the APK and data zip packers leave those files out. `--abi armv7` works as for Full.

Updating an installed app copies the new data over the old: files a newer copy no longer has (night maps, videos) stay on the device until a clean install, which also deletes the save (export it first).

## 3. Small APK + data zip (Android, all editions)

An APK with the data inside keeps it twice (the APK and the unpacked copy). The small APK has none and imports a zip once:

```bash
python3 build.py android --mini --no-embed   # Fura3DXPlus-Mini-noembed.apk (11 MB) + Fura3DXPlus-Mini-data.zip (517 MB)
```

Without `--mini` (or with `--lite`) the zip is made from `output/data`. On the device: install the APK, copy the zip over, open the app, press **IMPORT GAME DATA**, pick the zip, then delete the zip. Uninstalling removes the data; updating the app keeps it, and it is not asked for again (to replace the data, clear the app's storage, which also deletes its save: export the save first). `adb push` of the data folder works as before.

Code: `MainActivity.askForData` / `importData`; `build_apk.py --data-zip`.

## 4. Setup GUI (`tools/setup_gui/`)

A lightweight native desktop application (**~5.4 MB** standalone binary built with Rust **`eframe`/`egui`** + **`rfd`**) that renders an identical dark-arcade setup experience across **Linux, Windows, and macOS** while delegating all conversion and build logic to `setup.py` (single source of truth, zero duplicated logic, CLI `./setup.sh --cli` / `setup.bat --cli` always works as fallback).

#### Key Features
- **Edition Switcher:** Toggle between **FULL**, **LITE**, **MINI** and **MICRO** at any time; live `Built` badges update immediately for `output/` vs. `output/lite/`.
- **Smart One-Button Primary CTA:** Automatically adapts between `CONVERT DATA & BUILD` (first run) and `BUILD SELECTED PLATFORMS` (when `output/data/` is already ready, collapsing Card 1 to a green summary pill).
- **Native File/Folder Pickers + Drag-and-Drop:** Drop an arcade dump folder or Switch icon image anywhere onto the window.
- **Context-Sensitive Platform Controls:** Switch icon selector (`Default FDX` / `Custom`) and Android APK toggles (`--embed` / `--no-embed`, `Vulkan` / `GLES3`) appear only when those platforms are selected.
- **Structured Live Progress & Log Drawer:** Parses `[FURA_STEP i/n] ...` markers from `setup.py` (`FURA_GUI=1`), streams live color-coded logs into a collapsible drawer (auto-expands on failure), with one-click `Cancel`, `Copy Log`, and `Open output/`.

#### Building the Setup GUI

```bash
cargo build --release --manifest-path tools/setup_gui/Cargo.toml
cp target/release/Fura3DXPlus-Setup output/Fura3DXPlus-Setup
```

Once present in `./`, `output/`, or `target/release/`, running `./setup.sh` (Linux/macOS) or double-clicking `setup.bat` (Windows) launches the GUI automatically; pass `--cli` or any `--mode` arguments to run in terminal mode.

With **MINI** or **MICRO** selected the platforms are Android, **PlayStation 3** and (Micro only) **PSP**, with scenery, music, car texture, video, night city and Ghost Battle choices passed to `setup.py`. PS3 and PSP come out as an ISO, build on Linux only, and need their toolchains installed by hand ([`PS3_PSP.md`](../platforms/PS3_PSP.md)); `Check Tools` lists what is missing. The PSP has no memory for city buildings, so ticking it sets the scenery to none.

## 5. Packed formats

Little-endian. `"WPZ1"`, u32 block size (65536), u64 original size, u32 block count `n`, u64 file offsets `[n + 1]`, then the blocks. A block is a zlib stream, or the original bytes when its stored length equals its original length. A file that would not shrink by a tenth stays plain.

`src/render.c` reads it: `z_open` / `z_read` / `z_free` behind `pk_open` / `pk_read`, one decoded block cached per scene. Plain `WPK1/2/3` files go the old way, so every `v1.4.0` build reads both. **Older builds cannot read Mini data.**

- **Animation tables** (`menu.bin`, `menu_extra.bin`): after the sprites, either the table as it is, or u32 `0xFFFFFFFF`, u32 size, u32 packed size and the zlib stream (`anim_table`, `src/anm.c`).
- **`WMZ2`** (`meters.bin`): as `WMT2`, with a 16-byte table entry `{w, h, offset, packed size}`; packed size 0 means raw (`meters_index`, `src/hud.c`).
- **Night maps:** `city_path` (`src/app.c`) uses the day file when the night one is missing.

## 6. Porting to another fork

1. Copy the `WPZ1` block of `src/render.c`, `wpk_scene.z`, and use `pk_open` / `pk_read` for every pack read. Copy `anim_table` (`src/anm.c`), the `WMZ2` branch of `src/hud.c` and the fallback in `city_path`.
2. Copy `tools/mini.py` and `tools/edition_ribbon.py`; `mini.py` imports `ARCADE_ONLY` from `platform/android/build_apk.py`.
