# Unified Setup, Custom Assets & Switch Hardening — Fork Porting Guide

This guide documents **Fura3DXPlus**'s build/setup infrastructure, custom baked UI assets, trademark-free & custom Switch icon pipeline, Nintendo Switch runtime hardening, and standalone engine bugfixes — designed so you can reuse any piece in other **Super3DX+** forks.

---

## 1. Unified Cross-Platform Setup & Shared `output/` Layout

Stock Super3DX+ builds often duplicate the ~3 GB converted `data/` directory into the repo root, Linux output, and Switch output separately. Fura3DXPlus consolidates everything under a single gitignored `output/` tree driven by one cross-platform entry point:

```text
output/                           (gitignored)
├── data/                         SINGLE shared converted game data (never duplicated!)
│   ├── build-info.json           tracks region (Export/JPN) + Gemballa state
│   ├── menu.bin, menu_extra.bin, phys.img, cars/, sound/, ...
├── save/                         shared desktop save folder
├── linux/                        Fura3DXPlus + launcher referencing ../data/
├── windows/                      Fura3DXPlus.exe + launcher referencing ../data/
├── macos/                        macOS binary referencing ../data/
└── switch/
    ├── custom_icon.jpg           optional gitignored user Switch icon override
    └── Fura3DXPlus/
        └── Fura3DXPlus.nro       staged NRO (copy alongside output/data/ to SD card)
```

### Entry Points (`setup.py`, `setup.sh`, `setup.bat`)

| Usage | Command |
|---|---|
| Interactive menu (Linux / macOS / Windows) | `./setup.sh`, `setup.bat`, or `python3 setup.py` |
| Convert / update shared `output/data/` only | `python3 setup.py --mode data <arcade_dump> [--gemballa <jp_dump>]` |
| Rebuild platform binaries reusing `output/data/` | `python3 setup.py --mode build --platforms linux,switch` |
| Do both data + build | `python3 setup.py --mode both <arcade_dump> --platforms linux,switch` |
| Download / verify portable toolchains only | `python3 setup.py --mode tools [--platforms windows,switch]` |
| Set or reset custom Switch icon | `python3 setup.py --icon <image.png\|jpg\|webp\|default>` |

### Portable Switch Toolchain on Linux x86_64 (`platform/switch/build_switch.py`)

If `DEVKITPRO` is not set in the environment on Linux x86_64, [`platform/switch/build_switch.py`](../platform/switch/build_switch.py) automatically fetches and unpacks a self-contained devkitPro + libnx + `switch-sdl2` + `switch-mesa` + `switch-zlib` toolchain into `platform/switch/.devkitpro/` (removable at any time via `python3 platform/switch/build_switch.py clean-dkp`).

> **Critical Physics Invariant:** Always keep `Fura3DXPlus.nro` (or PC binary) and `output/data/phys.img` from the same `gensrc` build, or races will crash with `rc: bad address`. If a workspace path moves, delete stale `.d` files (`rm -rf platform/switch/build`) before rebuilding.

---

## 2. Default Trademark-Free Switch Icon + Custom Icon Override

Horizon OS and Sphaira forwarders require NRO icons to be strictly **256×256, 8-bit RGB, non-progressive baseline JFIF JPEG** (< 128 KB).

- **Tracked Default Icon ([`platform/switch/icon.jpg`](../platform/switch/icon.jpg)):** Clean trademark-free bold black **`FDX`** on pure white (~8 KB, 256×256 baseline RGB JFIF JPEG).
- **Local User Custom Icon (`output/switch/custom_icon.jpg`, gitignored):**
  - `build.py` (`install_switch_icon()`) accepts any PNG/JPG/WEBP via `--icon <path>` (or interactive `setup.py` menu option `5) Set / reset custom Switch icon`), center-crops it square, resizes with Lanczos to `256×256`, composites RGBA transparency over white, and saves a Horizon-safe non-progressive baseline RGB JPEG to `output/switch/custom_icon.jpg`.
  - Passing `--icon default` (or `reset`) removes `output/switch/custom_icon.jpg` so builds revert cleanly to `platform/switch/icon.jpg`.
  - `platform/switch/Makefile` declares `ICON ?= ...` and `SWITCH_ICON := $(ICON)` as a prerequisite of `$(OUTPUT).nro`, so switching icons automatically triggers `elf2nro` to rebuild the `.nro` cleanly.

---

## 3. Custom Baked Arcade Disc Icons & Topbar Headlines

Fura3DXPlus adds custom arcade selector discs (**`Single Player`**, **`Local Multi`**, **`NPC versus`**) and glowing red topbar headlines (**`"Select play mode"`**, **`"Local multiplayer"`**, **`"NPC versus battle"`**) matching Super3DX+'s exact `vsdiscs.py` / `headline.py` visual style.

- **Implementation ([`tools/pack_fura_discs.py`](../tools/pack_fura_discs.py) called directly from [`tools/extrapack.py`](../tools/extrapack.py)):**
  - `build_fura_sprites()` generates the high-resolution supersampled (`SS = vsdiscs.SS`) disc icons, translucent description bands, and glowing red headlines into `EX_DISC_BASE` (`116000+`) and `EX_TITLE_BASE` (`116100+`).
  - **Why bake inside `extrapack.py` instead of patching `menu_extra.bin` afterward?** Calling `pack_fura_discs.build_fura_sprites()` inside `tools/extrapack.py` guarantees custom buttons **never revert** when users rebuild `output/data/` for Export, Japan, or Gemballa dumps!
  - `tools/pack_fura_discs.py` can also patch an existing `menu_extra.bin` `WMN3` archive in-place when run standalone during rapid UI iteration.

---

## 4. Nintendo Switch Runtime Hardening (`platform/switch/`)

When porting Super3DX+ to Nintendo Switch (or syncing a Switch fork), keep these Horizon OS engineering essentials intact:

| Feature | Implementation | Why It Matters |
|---|---|---|
| **8 MB Main Thread Stack** | `u32 __nx_main_thread_stack_size = 8 * 1024 * 1024;` (`main_switch.c`) | Required by statically recompiled `phys_rc.c` call depth. |
| **Safe Official DVFS Clock Boost** | `nx_boost_clocks_init()` / `nx_boost_clocks_restore()` via `clkrst` (`1785 / 768 (460.8 handheld) / 1600 MHz`) | Hits locked 60 FPS; sessions are closed immediately so `sys-clk` / overlays can still override, and original clocks are restored on exit. |
| **GLES2 Performance Shims** | Force-included [`platform/switch/nxport.h`](../platform/switch/nxport.h) (`glFinish() -> glFlush()`, no-op `glCopyTexSubImage2D`, mutex-safe `pread()`) | Prevents CPU-GPU pipeline stalls on `switch-mesa/nouveau` without modifying upstream `src/` GL calls. |
| **Zero Missing-File Log Spam** | `--wrap=fopen` checking `stat()` before probing read-only files + blocking `perf.log` writes | Eliminates Horizon OS / Ryujinx `ServiceFs OpenFile failed (202)` spam and SD-card write stalls. |
| **Safe Atomic Save Replacement** | `--wrap=rename` removing target before `rename()` + `recover_stranded_tmp_saves()` | Prevents Horizon OS `EEXIST` failures during atomic save writes and recovers `.tmp` saves after crashes. |
| **64 KB RAM-Buffered Log** | `setvbuf(stderr, log_buf, _IOFBF, 65536)` redirected to `<save_dir>/log.txt` (with `log_scrub_file()` on prior run) | Prevents per-frame `fprintf(stderr, ...)` calls from stalling gameplay on synchronous FAT32 SD writes. |
| **Physical Switch Button Labels** | `--wrap=bind_name` / `--wrap=bind_axis_name` + SDL A/B raw button auto-detection (`PAD_SWAP`) | In-game Controls menu shows physical Switch `A/B/X/Y/L/R/ZL/ZR/+/-` regardless of `switch-sdl2` mapping quirks. |
| **Per-Player Native HD Rumble** | `nx_rumble_init()` / `nx_rumble_send_p(0..3, lo, hi)` across Handheld, Pro Controller, Dual Joy-Con, and Single Joy-Con | Full 4-player tactile feedback in Local Split-Screen and Single Player. |
| **Forwarder-Safe Dynamic SD Discovery** | Strips quotes on `argv[0]`, ignores empty or `.nro` positional args in `argv[1+]`, checks `<nro_dir>/data`, `<nro_dir>/<stem>/data`, `cwd/data`, then scans `sdmc:/switch/*/data` (skipping legacy `super3dx*` folders) | Works cleanly from hbmenu, Sphaira forwarders, renamed folders, and Ryujinx without colliding with legacy `super3dx*` installs. |
| **Hardware RNG** | `randomGet()` via libnx under `#ifdef __SWITCH__` (`src/net.c`) | Avoids failing `/dev/urandom` reads on Horizon OS. |

---

## 5. Standalone Engine & Arcade Bugfixes Included

If you are syncing or cherry-picking fixes into another Super3DX+ fork, these three engine fixes are completely standalone:

1. **Story Mode Cutscene Countdown / GO Sound Bug (B-398, commit `03eec89`):**
   - **Symptom:** Leaving a race early (before countdown ended) and starting a Story chapter triggered `ti_count2` and `"GO!"` sounds on frame 1 of the story cutscene because previous race sound state wasn't cleared.
   - **Fix:** Reset race countdown / timer sound state cleanly whenever a race exits or a story cutscene begins (`src/app.c` / `src/sound.c`).
2. **Route-Change Junction Arrows Visibility & Local Multi Deduplication (commit `972be0a`):**
   - **Symptom:** Big blue/orange route-choice destination boards failed to appear during the decision window (only flashing the border after passing the fork), and in Local Multi, shared global junction state double-triggered across viewports.
   - **Fix:** Maintain per-slot junction state (`junction_step_slot(slot, ...)` / `junction_draw_slot(slot, ...)`) in [`src/app.c`](../src/app.c) and render the orange/blue destination boards + flare cleanly per viewport in [`src/hud.c`](../src/hud.c).
3. **Local Multi `3 - 2 - 1 - GO` Countdown Sound Restoration (commit `03eec89`):**
   - **Fix:** Drive arcade countdown, `TIME EXTEND`, and route-sign sound cues from `G.local_car[0].race` inside `local_race_frame()` (`src/app.c`) while deduplicating the 1 km warning alarm to a single active source.

---

## 6. Reference Files in Fura3DXPlus

| File | Role |
|---|---|
| [`setup.py`](../setup.py), [`setup.sh`](../setup.sh), [`setup.bat`](../setup.bat), [`build.py`](../build.py) | Unified cross-platform setup, shared `output/` layout, `--icon` conversion |
| [`tools/pack_fura_discs.py`](../tools/pack_fura_discs.py), [`tools/extrapack.py`](../tools/extrapack.py) | Custom baked arcade disc icons & topbar headlines in `menu_extra.bin` |
| [`platform/switch/main_switch.c`](../platform/switch/main_switch.c), [`platform/switch/nxport.h`](../platform/switch/nxport.h), [`platform/switch/Makefile`](../platform/switch/Makefile), [`platform/switch/build_switch.py`](../platform/switch/build_switch.py) | Switch frontend, DVFS boost, HD Rumble, `stat`/`rename` wrappers, portable devkitPro |
| [`platform/switch/icon.jpg`](../platform/switch/icon.jpg) | Trademark-free default `FDX` 256×256 baseline JPEG icon |
