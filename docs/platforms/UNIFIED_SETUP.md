# Setup and the shared `output/` folder

**Status:** works for Linux, Windows, macOS, Nintendo Switch and Android.

## 1. One data folder for every platform

The converted game data is about 3 GB. Super3DX+'s own builds often keep a copy for each platform; here every platform uses the one in `output/data/`. The whole `output/` folder is left out of git.

```text
output/                           (gitignored)
├── data/                         the converted game data, shared by all
│   ├── build-info.json           tracks region (Export/JPN) + Gemballa state
│   ├── menu.bin, menu_extra.bin, phys.img, cars/, sound/, ...
├── save/                         shared desktop save folder
├── mods/                         liveries, name plates and music packs made or imported in the game
├── dlc/                          installed/unpacked DLC packs
├── dlc_packs/                    optional staging folder for .F3DLC archives
├── linux/                        Fura3DXPlus + launcher referencing ../data/
├── windows/                      Fura3DXPlus.exe + launcher referencing ../data/
├── macos/                        macOS binary referencing ../data/
├── android/                      Fura3DXPlus.apk (--embed) / Fura3DXPlus-noembed.apk
└── switch/
    ├── custom_icon.jpg           optional gitignored user Switch icon override
    └── Fura3DXPlus/
        └── Fura3DXPlus.nro       staged NRO (copy alongside output/data/ to SD card)
```

## 2. What a download has in it

A release is the source code of its tag, as GitHub packs it, and the text of the change log. The setup's window lies in the main folder, ready to start: `setup-gui.exe`, `setup-gui-linux`, `setup-gui-macos` ([guide](../features/EDITIONS.md#4-setup-app-toolssetup_gui)). `setup.bat` and `setup.sh` open the text menu, and on Windows `setup.bat` offers to install Python when there is none. There is no finished game inside, because part of its source is made from your own dump.

## 3. Commands

| To do this | Run |
|---|---|
| Open the setup window | `setup-gui.exe`, `./setup-gui-linux` or `./setup-gui-macos` |
| Open the text menu | `./setup.sh`, `setup.bat` or `python3 setup.py` |
| Convert or update `output/data/` | `python3 setup.py --mode data <arcade_dump> [--gemballa <jp_dump>]` |
| Build platforms from the data already there | `python3 setup.py --mode build --platforms linux,switch,android` |
| Build Mini or Micro (Android) | `python3 setup.py --mode build --edition micro --platforms android` |
| Convert and build | `python3 setup.py --mode both <arcade_dump> --platforms linux,switch` |
| Use the data of an earlier build (its folder, or the data zip for Android) | `python3 setup.py --mode adopt <folder_or_zip>` ([more](../features/EDITIONS.md#taking-over-a-build-you-already-have)) |
| Install the newest release into this folder | `python3 setup.py --mode update` ([more](../features/EDITIONS.md#new-versions)) |
| Show the data, the dump and the tools as JSON | `python3 setup.py --mode status [<arcade_dump>]` |
| Download or check the build tools | `python3 setup.py --mode tools [--platforms windows,switch,android]` |
| Set or reset the Switch icon | `python3 setup.py --icon <image.png\|jpg\|webp\|default>` |

## 4. Build tools it brings along

- **Python:** its own environment in `.super3dx/venv/`.
- **Windows builds on Linux or macOS:** Zig, handled by `build.py`.
- **Switch on 64-bit Linux and Windows (`platform/switch/build_switch.py`):** if there is no devkitPro, it downloads one with `libnx`, `deko3d`, `uam`, `switch-sdl2` and `switch-zlib` into `platform/switch/.devkitpro/`. `python3 platform/switch/build_switch.py clean-dkp` removes it.
- **Android (`platform/android/build_apk.py`):** builds the APK, `--embed` with the data inside or `--no-embed` without, and always signs it with the same key ([`ANDROID.md`](ANDROID.md)). It needs the Android SDK, which it does not download.

> Keep the program (`Fura3DXPlus`, `Fura3DXPlus.nro`, `Fura3DXPlus.apk`) and `output/data/phys.img` from the same `gensrc`, or races crash with `rc: bad address`. If you move the project folder, delete the old `.d` files (`rm -rf platform/switch/build`) before you build again.

## 5. Files

| File | What it does |
|---|---|
| [`setup.py`](../../setup.py), [`setup.sh`](../../setup.sh), [`setup.bat`](../../setup.bat), [`build.py`](../../build.py) | The setup, the `output/` folder, the `--icon` conversion |
| [`tools/setup_adopt.py`](../../tools/setup_adopt.py) | Takes over the data, saves and mods of an earlier build |
| [`tools/setup_gui/`](../../tools/setup_gui/) | The Setup app ([guide](../features/EDITIONS.md#4-setup-app-toolssetup_gui)) |
| [`platform/switch/build_switch.py`](../../platform/switch/build_switch.py) | Downloads devkitPro, builds without `make`, and puts the Switch build in place |
| [`platform/android/build_apk.py`](../../platform/android/build_apk.py) | Builds the Android APK (`arm64-v8a`, or 32-bit with `--abi armv7`; `--embed` / `--no-embed` / `--novk`) |
