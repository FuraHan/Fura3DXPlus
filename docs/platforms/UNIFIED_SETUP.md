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
├── bgm/                          optional user Custom Music folder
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

## 2. Commands

| To do this | Run |
|---|---|
| Open the menu (or the Setup GUI, once it is built) | `./setup.sh`, `setup.bat` or `python3 setup.py` |
| Convert or update `output/data/` | `python3 setup.py --mode data <arcade_dump> [--gemballa <jp_dump>]` |
| Build platforms from the data already there | `python3 setup.py --mode build --platforms linux,switch,android` |
| Build Mini or Micro, also as PS3 / PSP ISOs (Linux; [`PS3_PSP.md`](PS3_PSP.md)) | `python3 setup.py --mode build --edition micro --platforms android,ps3,psp` |
| Convert and build | `python3 setup.py --mode both <arcade_dump> --platforms linux,switch` |
| Download or check the build tools | `python3 setup.py --mode tools [--platforms windows,switch,android]` |
| Set or reset the Switch icon | `python3 setup.py --icon <image.png\|jpg\|webp\|default>` |

## 3. Build tools it brings along

- **Python:** its own environment in `.super3dx/venv/`.
- **Windows builds on Linux or macOS:** Zig, handled by `build.py`.
- **Switch on Linux x86_64 (`platform/switch/build_switch.py`):** without a `DEVKITPRO` in the environment it downloads devkitPro with `libnx`, `deko3d`, `uam`, `switch-sdl2` and `switch-zlib` into `platform/switch/.devkitpro/`. `python3 platform/switch/build_switch.py clean-dkp` removes it.
- **Android (`platform/android/build_apk.py`):** builds the APK, `--embed` with the data inside or `--no-embed` without, and always signs it with the same key ([`ANDROID.md`](ANDROID.md)). It needs the Android SDK, which it does not download.

> Keep the program (`Fura3DXPlus`, `Fura3DXPlus.nro`, `Fura3DXPlus.apk`) and `output/data/phys.img` from the same `gensrc`, or races crash with `rc: bad address`. If you move the project folder, delete the old `.d` files (`rm -rf platform/switch/build`) before you build again.

## 4. Files

| File | What it does |
|---|---|
| [`setup.py`](../../setup.py), [`setup.sh`](../../setup.sh), [`setup.bat`](../../setup.bat), [`build.py`](../../build.py) | The setup, the `output/` folder, the `--icon` conversion |
| [`platform/switch/build_switch.py`](../../platform/switch/build_switch.py) | Downloads devkitPro and puts the Switch build in place |
| [`platform/android/build_apk.py`](../../platform/android/build_apk.py) | Builds the Android APK (`arm64-v8a`, or 32-bit with `--abi armv7`; `--embed` / `--no-embed` / `--novk`) |
