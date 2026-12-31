# Notice & Attributions

**Fura3DXPlus** is an unofficial Nintendo Switch homebrew port derived from **Super3DX+ NX**, **Super3DX+**, and **Re3DX+**.

## Project Credits

- **Fura3DXPlus:** FuraHan (2026)
- **Super3DX+ NX (Nintendo Switch Port):** Holymagi (2026) — Switch platform layer (`platform/switch`), `setup-switch.bat` build pipeline, physics build fixes, and Switch networking/NRO packaging.
- **Super3DX+ (Upstream):** smolderyguest and contributors — core engine enhancements, game mode restorations, graphics/audio fixes, and build tooling.
- **Re3DX+ (Original Reimplementation):** Original Re3DX+ authors and contributors.
- **Modded cars (`v1.8.0`):** kaiffu ([github.com/kaiffu207-bit](https://github.com/kaiffu207-bit)). Their work on Assetto Corsa mods showed the layout of `.kn5` and `.ksanim` files and the timing of the running characters' steps. Three kinds of dials are drawn after theirs. They also found the stutter from the title to the main menu.

## Third-Party Libraries & Toolchains

This port relies on the following open-source libraries and toolchains (each subject to its respective license):

- **devkitPro / devkitA64 & libnx** — Nintendo Switch homebrew toolchain and system library
- **SDL2 (`switch-sdl2`)** — Windowing, input, and audio abstraction
- **Mesa / GLAD (`switch-mesa`, `switch-glad`)** — OpenGL ES 3.2 graphics backend
- Other third-party components located in `third_party/`

The Android app writes the songs of music packs with **libogg** and **libvorbis** by the Xiph.Org Foundation: BSD licence. They are not in this repository.
`platform/android/build_apk.py` downloads their source, with a fixed version and checksum, and their licence is in the file `COPYING` of each. Everything in
`third_party/` is by others too, each under its own licence, named in its files.

The letters of the MODS screens' titles (`src/uifont.h`) are drawn from **Libre Franklin** by the Libre Franklin Project Authors: SIL Open Font License 1.1
(`tools/headline/fonts/OFL-librefranklin.txt`).

## What the licence covers

The MIT licence in [`LICENSE`](LICENSE) covers only the port's own source code and tools in this
repository. It does not cover WANGAN MIDNIGHT MAXIMUM TUNE 3DX+ or any of its
content (names, trademarks, characters, art, music, sound, vehicle brands and
other protected material), whose rights belong to their respective owners.

## Copyright & Trademarks

*Wangan Midnight Maximum Tune 3DX+* and all related names, assets, and trademarks belong to **Bandai Namco Entertainment** and their respective owners. This repository is an independent, non-commercial homebrew project and distributes **source code only**—no original game files or copyrighted assets are included.
