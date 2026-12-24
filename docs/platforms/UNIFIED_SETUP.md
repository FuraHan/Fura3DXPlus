# Unified Cross-Platform Setup & Shared `output/` Layout

**Status:** Implemented & Verified — Linux, Windows, macOS, Nintendo Switch, and Android.

---

## 1. Shared `output/` Layout (Zero Data Duplication)

Stock Super3DX+ builds often duplicate the ~3 GB converted `data/` directory into the repo root, Linux output, and Switch output separately. Fura3DXPlus consolidates everything under a single gitignored `output/` tree driven by one cross-platform entry point:

```text
output/                           (gitignored)
├── data/                         SINGLE shared converted game data (never duplicated!)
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

---

## 2. Entry Points (`setup.py`, `setup.sh`, `setup.bat`)

| Usage | Command |
|---|---|
| Interactive menu (Linux / macOS / Windows) | `./setup.sh`, `setup.bat`, or `python3 setup.py` |
| Convert / update shared `output/data/` only | `python3 setup.py --mode data <arcade_dump> [--gemballa <jp_dump>]` |
| Rebuild platform binaries reusing `output/data/` | `python3 setup.py --mode build --platforms linux,switch,android` |
| Mini / Micro, also as PS3 / PSP ISOs (Linux; [`PS3_PSP.md`](PS3_PSP.md)) | `python3 setup.py --mode build --edition micro --platforms android,ps3,psp` |
| Do both data + build | `python3 setup.py --mode both <arcade_dump> --platforms linux,switch` |
| Download / verify portable toolchains only | `python3 setup.py --mode tools [--platforms windows,switch,android]` |
| Set or reset custom Switch icon | `python3 setup.py --icon <image.png\|jpg\|webp\|default>` |

---

## 3. Portable Toolchains

- **Python venv:** Automatically created and reused at `.super3dx/venv/`.
- **Windows cross-compile on Linux/macOS:** Portable Zig toolchain managed by `build.py`.
- **Nintendo Switch on Linux x86_64 (`platform/switch/build_switch.py`):** If `DEVKITPRO` is not set in the environment, automatically fetches and unpacks a self-contained devkitPro + `libnx` + `deko3d` + `uam` + `switch-sdl2` + `switch-zlib` toolchain into `platform/switch/.devkitpro/` (removable via `python3 platform/switch/build_switch.py clean-dkp`).
- **Android (`platform/android/build_apk.py`):** Builds `arm64-v8a` Vulkan APKs with persistent signing keystore (`--embed` standalone or `--no-embed` fast dev APK; see [`ANDROID.md`](ANDROID.md)).

> **Critical Physics Invariant:** Always keep your platform binary (`Fura3DXPlus`, `Fura3DXPlus.nro`, `Fura3DXPlus.apk`) and `output/data/phys.img` from the same `gensrc` build, or races will crash with `rc: bad address`. If a workspace path moves, delete stale `.d` files (`rm -rf platform/switch/build`) before rebuilding.

---

## 4. Reference Files

| File | Role |
|---|---|
| [`setup.py`](../../setup.py), [`setup.sh`](../../setup.sh), [`setup.bat`](../../setup.bat), [`build.py`](../../build.py) | Unified cross-platform setup, shared `output/` layout, `--icon` conversion |
| [`platform/switch/build_switch.py`](../../platform/switch/build_switch.py) | Portable devkitPro bootstrapper and Switch staging |
| [`platform/android/build_apk.py`](../../platform/android/build_apk.py) | Android `arm64-v8a` APK builder (`--embed` / `--no-embed` / `--novk`) |
