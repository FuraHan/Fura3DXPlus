# Editions (Full, Lite, Mini, Micro) and the Setup app

**Status:** works (`v1.4.0`).

| Edition | Code | Data | Platforms | Android app id | Build |
|---|---|---|---|---|---|
| **Full** | all features | `output/data` | all | `com.furahan.fura3dxplus` | default |
| **Lite** | `-DFURA_LITE` | `output/data` | all | `….lite` | `--lite` / `--edition lite` |
| **Mini** | Full's | `output/mini/data` | Android | `….mini` | `build.py android --mini` / `--edition mini` |
| **Micro** | Lite's | `output/mini/data` | Android | `….micro` | `build.py android --micro` / `--edition micro` |

All four install side by side; each app has its own save (move it with **GAMEPLAY > SAVE DATA** export / import). Lite, Mini and Micro icons carry a corner ribbon (`tools/edition_ribbon.py`), on Android (launcher icon and TV banner) and the Lite Switch NRO (`output/lite/switch/lite_icon.jpg`), over the default art or a custom icon.

## 1. Lite (`-DFURA_LITE`)

Lite is Super3DX+ `v1.3.3` built from this repository with `-DFURA_LITE`. It is not the Lite app for old Android phones that Super3DX+ 1.3.3 added; that one is not included, use Mini or Micro. It has this fork's platforms, graphics backends, stability fixes and network fixes, and none of its new modes.

| In Lite | Full only |
|---|---|
| Everything in Super3DX+ `v1.3.3`: story, Time Attack, 10 outrun, LAN and online versus, Free Drive, Gemballa, neon glow and the rest | Experimental Lab (`MENU_LAB`, `lab_cfg`) |
| Nintendo Switch 1: `deko3d` (`dkgl`) with its memory allocator, `clkrst` clock boost, HD Rumble, `PAIR CONTROLLERS`, safe `.tmp` saves | Open Free Roam and custom `.F3DLC` maps (`MENU_FREEROAM`, `src/collide.c`, `car_cmap_*`) |
| Android `arm64-v8a`: Vulkan (`vkgl.c`, with the fix for flashing reflections), GLES3, AAudio, the system's keyboard, APKs with `--embed` or `--no-embed`. Touch controls are upstream's | DLC packs (`MENU_DLC`, `src/dlc.c`) and [mods](MODS.md) (`MENU_MODS`, `src/s3mod.c`). The plain picture in `mods/nameplate` works in Lite too |
| Network: hosting over ZeroTier on Switch (`zerotier-nx`, `ztnx:ctl`), `lan_peers.txt`, the fix for the `yt::CBranch` deadlock, `vs_server.py` clock sync, typing and `Ctrl+V` in the address field on PC | Split-screen for 2 to 4 players, tabletop mode, CPU drivers (`MENU_LOCAL_SETUP`, `MENU_NPC_VS`, `VS_AI`, `src/ai.c`) |
| The same `output/data/` as Full. It also reuses Full's `phys_rc.o`, so a rebuild takes 5 to 10 s | The new cameras (`Hood`, `Dynamic Chase`, `Action`, `Mounted`, `Drift`, `Drone`), `CAMERA DISTANCE` (`V`), `SHOWCASE` (`B` / `SELECT`) |

#### Installed beside Full

| | Full | Lite |
|---|---|---|
| Output folder | `output/{linux,windows,macos,switch,android}/` | `output/lite/{linux,windows,macos,switch,android}/` |
| Program on PC | `Fura3DXPlus` / `Fura3DXPlus.exe` | `Fura3DXPlusLite` / `Fura3DXPlusLite.exe` |
| Switch file | `sdmc:/switch/Fura3DXPlus/Fura3DXPlus.nro` | `sdmc:/switch/Fura3DXPlusLite/Fura3DXPlusLite.nro` |
| Switch title ID (NACP) | `0100F4A03D000000` | `0100F4A03D000001` |
| Android package | `com.furahan.fura3dxplus` | `com.furahan.fura3dxplus.lite` |

#### Building Lite from the command line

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

A second run redoes only the files whose source or options changed (`output/mini/data/mini.json`). Unchanged files are copies, not links, so editing the Mini folder never touches `output/data/`. After the data is converted again, run `tools/mini.py` again before building the APK.

`setup.py --mode build --edition mini|micro --platforms android [--no-embed]` takes the same options, runs `tools/mini.py` and then builds the APK. A game run on a data folder without `--save` leaves its save and log there; the APK and data zip packers leave those files out. `--abi armv7` works as for Full.

Updating an installed app copies the new data over the old: files a newer copy no longer has (night maps, videos) stay on the device until a clean install, which also deletes the save (export it first).

## 3. Small APK + data zip (Android, all editions)

An APK with the data inside keeps it twice (the APK and the unpacked copy). The small APK has none and imports a zip once:

```bash
python3 build.py android --mini --no-embed   # Fura3DXPlus-Mini-noembed.apk (11 MB) + Fura3DXPlus-Mini-data.zip (517 MB)
```

Without `--mini` (or with `--lite`) the zip is made from `output/data`. On the device: install the APK, copy the zip over, open the app, press **IMPORT GAME DATA**, pick the zip, then delete the zip. Uninstalling removes the data; updating the app keeps it, and it is not asked for again.

**New data later:** `GAMEPLAY > SAVE DATA > IMPORT GAME DATA` starts the game again and asks for the zip. The zip is read through first, so a wrong or broken one changes nothing. Your save stays as it is, and `KEEP THE DATA I HAVE` goes back to the game. If the copying itself stops half way (no space left), the app asks for the zip again at the next start. Files the new data no longer has stay on the device.

`adb push` of the data folder works as before.

Code: `MainActivity.askForData` / `importData`; `build_apk.py --data-zip`.

## 4. Setup app (`tools/setup_gui/`)

A window for Windows, Linux and macOS that converts the game's data and builds the game for the platforms you choose. It is in the main folder of every download and clone: `setup-gui.exe`, `setup-gui-linux` (64-bit PC) and `setup-gui-macos`. It only shows the choices: `setup.py` does all the converting and building, so the program has to stay in its folder. The text menu (`./setup.sh`, `setup.bat`) does the same jobs. What the menu does not ask, such as the cuts of Mini and Micro or the graphics on Android, are options: `python3 setup.py --help`.

The programs are not signed, so Windows or macOS may warn you or refuse to open them. The text menu works without them.

![The page Your game, with an earlier build found](../images/setup-app-game.png)

| Page | What you do there |
|---|---|
| **Game** | Choose your game folder, or drop it on the window. The app says which version it is, or what is wrong with it. With both versions you get the English game with the three Gemballa cars; add either one first, or drop both together. `ADVANCED` has the choices you rarely need: skip music and movies, convert everything again |
| **Build** | Choose the edition and switch platforms on. Each one shows whether it was built already and whether its tools are here. Only the options of what you switched on are shown (Switch icon, Android graphics, data inside the app or beside it, the cuts of Mini and Micro) |
| **Tools** | Every tool a build needs: found, downloaded by the setup, or to be installed by you, with the command to copy |
| **Log** | Everything the setup wrote, to copy or to open as a file |

`Build` converts the data first when that is needed. The bar at the bottom shows the step and the time left. `Stop` ends everything that was started; finished work is kept. Closing the window during a build asks first.

![A build at work](../images/setup-app-build.png)

When it is done, it says what to do with each platform: play it here, which files go on the Switch's card, which file goes to the phone.

![What to do with a finished build](../images/setup-app-done.png)

If something fails, the reason is shown in words, with a button to the log.

### New versions

When it starts, the app asks GitHub for the newest release. If there is one, `Update` downloads its source code, replaces the setup's own files and starts the new app. Your game, data, saves and mods are not touched, and files that were replaced are kept in `build/update-backup/`. The next build then makes only the parts of the data that changed. The text menu asks the same question when it starts, and `python3 setup.py --mode update` does it directly.

- A git clone is not changed: the app only says to use `git pull`.
- The game itself does not look for updates, and nothing is installed without your press of the button.
- `SUPER3DX_NO_UPDATE=1` in the environment switches the check off.

Code: `tools/updater.py`, test: `tools/test/updater_test.py`.

### Taking over a build you already have

The data of an earlier build can be used again, so a new version does not convert the game a second time. `ALREADY CONVERTED?` on the page **Game** takes:

- the folder of an earlier Fura3DXPlus or Super3DX+ (tried with Super3DX+ `v1.3.3`), or only its data folder;
- the data zip made for Android.

A build that lies beside the setup's folder is found by itself. The data is copied and the earlier build stays as it is. Its saves, mods and DLC come along where this copy has none yet. When this version makes some parts of the data differently, only those are made again, which needs your game folder. Not accepted: the smaller data of Mini and Micro, the data of the PS3 and PSP versions, and data from an unknown version of the arcade game.

The same without the window:

```bash
python3 setup.py --mode adopt /path/to/earlier/build
python3 setup.py --mode both /path/to/3dxplus_dump --keep-data --platforms linux   # only the quick steps are made again
```

### Building the app

```bash
cargo run --release --locked     # from the main folder
```

The three programs in the main folder are built on GitHub (steps: [`RELEASE.md`](../dev/RELEASE.md)). `tools/test/check_app.py` says whether they are older than their source. The app needs OpenGL 2.1 or newer; without it, it says so and names the text menu.

How it talks to `setup.py`: `--mode status` prints one line of JSON (the data, the dump, the tools). With `FURA_GUI=1` a build also prints `[FURA_STEP i/n]`, `[FURA_BAR part seconds]` and `[FURA_FAIL] {...}`. The rules stay in Python (`data_work()`, `tool_status()` in `setup.py`, `tools/setup_adopt.py`); the app draws them. It has no pictures of the arcade game in it: the look of the menus is drawn by code (`theme.rs`), with the font Libre Franklin (OFL, `tools/setup_gui/fonts/`).

The PlayStation 3 and PSP versions use the data of Mini and build from their own repositories: [Fura3DXPlus-PS3](https://github.com/FuraHan/Fura3DXPlus-PS3), [Fura3DXPlus-PSP](https://github.com/FuraHan/Fura3DXPlus-PSP).

## 5. Packed formats

Little-endian. `"WPZ1"`, u32 block size (65536), u64 original size, u32 block count `n`, u64 file offsets `[n + 1]`, then the blocks. A block is a zlib stream, or the original bytes when its stored length equals its original length. A file that would not shrink by a tenth stays plain.

`src/render.c` reads it: `z_open` / `z_read` / `z_free` behind `pk_open` / `pk_read`, one decoded block cached per scene. Plain `WPK1/2/3` files go the old way, so every `v1.4.0` build reads both. Older builds cannot read Mini data.

- **Animation tables** (`menu.bin`, `menu_extra.bin`): after the sprites, either the table as it is, or u32 `0xFFFFFFFF`, u32 size, u32 packed size and the zlib stream (`anim_table`, `src/anm.c`).
- **`WMZ2`** (`meters.bin`): as `WMT2`, with a 16-byte table entry `{w, h, offset, packed size}`; packed size 0 means raw (`meters_index`, `src/hud.c`).
- **Night maps:** `city_path` (`src/app.c`) uses the day file when the night one is missing.

## 6. Porting to another fork

1. Copy the `WPZ1` block of `src/render.c`, `wpk_scene.z`, and use `pk_open` / `pk_read` for every pack read. Copy `anim_table` (`src/anm.c`), the `WMZ2` branch of `src/hud.c` and the fallback in `city_path`.
2. Copy `tools/mini.py` and `tools/edition_ribbon.py`; `mini.py` imports `ARCADE_ONLY` from `platform/android/build_apk.py`.
