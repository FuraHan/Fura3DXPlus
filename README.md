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

- **Up to Date with Super3DX+ v1.1.2:** Includes oncoming-lane traffic, stage effects (speed cameras, factory smoke, city street lights), tail-lamp trails, Free Drive, Time Attack records, `VS_BUILD 173`, and audio/visual refinements.
- **Native 60 FPS Performance:** Runs via OpenGL ES (`switch-mesa`) with Switch-tuned performance shims, 8 MB physics stack, and safe Horizon OS DVFS clock boost via `clkrst` (`sys-clk` compatible, restored on exit).
- **Native Switch Controls & HD Rumble:** Physical Switch button labels (`A`/`B`/`X`/`Y`/`ZL`/`ZR`/`L`/`R`/`+`/`-`), rebindable buttons/axes, capacitive touch menu navigation, and native `libnx` HD Rumble.
- **Complete Game Modes:** Story Mode (with Win Streak, Mileage Tally, and Car Aura), 10 Outrun, Time Attack, Free Drive, and LAN/Online Versus.
- **Reuses Existing Desktop Builds & Offers Tool Setup:** Run `./setup.sh` / `setup.bat` once for Linux/Windows/macOS, then run `./setup-switch.sh` / `setup-switch.bat` (pass `-y` / `--yes` to auto-accept prompts). It detects and offers to install missing tools (`.super3dx/venv`, Zig, devkitPro / Switch portlibs), reuses your converted `data/`, builds `Fura3DXPlus.nro`, and stages `output-switch/`.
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

## Building from Source

1. Clone or download this repository.
2. Build the desktop port first (`./setup.sh` on Linux/macOS or `setup.bat` on Windows) — or locate an already-built `Fura3DXPlus-Export` / `Fura3DXPlus-Japan` folder from another platform.
3. Run the Switch setup script for your OS:
   - **Windows:** Double-click **`setup-switch.bat`** (or drag & drop your `Fura3DXPlus-Export` build folder onto the script).
   - **Linux / macOS:** Run `./setup-switch.sh` (or `./setup-switch.sh /path/to/Fura3DXPlus-Export`).
4. The script will automatically:
   - Reuse the already-converted `data/` from your desktop build (no hour-long re-conversion).
   - Check for and offer to install any missing tools (local Python `.super3dx/venv`, Zig, and devkitPro / Switch portlibs; pass `-y` / `--yes` to auto-accept).
   - Verify or regenerate matching C headers + synchronized `data/phys.img` (`gensrc`) if needed.
   - Compile `Fura3DXPlus.nro` and package everything into `output-switch/`.

> [!WARNING]
> Always keep `Fura3DXPlus.nro` and `data/phys.img` from the **exact same build**. Mixing files from different builds will cause `rc: bad address` crashes when entering a race.

---

## Installation on Switch

Copy the contents of `output-switch/` to the root of your Nintendo Switch SD card so the directory structure matches this layout:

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

### 📜 Credits & License
- **Fura3DXPlus:** FuraHan
- **Nintendo Switch Port (Super3DXPlus-NX / NSwitch3DX+):** Holymagi, FuraHan (dedicated Switch frontend, HD Rumble, `clkrst`, v1.2.1 sync, desktop-build-reusing Switch setup)
- **Upstream Projects (Super3DX+ & Re3DX+):** [smolderyguest](<https://github.com/smolderyguest/Super3DXPlus>), [Allannn-sudo](<https://github.com/Allannn-sudo>), & other contributors — see `NOTICE.md` for full attributions.
- **License:** Distributed under the **MIT License** — see `LICENSE` for details.
