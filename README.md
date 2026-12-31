# Fura3DXPlus

![Platforms](https://img.shields.io/badge/Platforms-Linux%20%7C%20Windows%20%7C%20macOS%20%7C%20Switch%201%20%7C%20Android-2F80ED?style=flat-square)
![Release](https://img.shields.io/badge/Release-v1.7.3-brightgreen?style=flat-square)
![License](https://img.shields.io/badge/License-MIT-blue?style=flat-square)

An unofficial port of *Wangan Midnight Maximum Tune 3DX+* for Linux, Windows, macOS, Nintendo Switch 1 and Android. It is FuraHan's fork of [Super3DX+](https://github.com/smolderyguest/Super3DXPlus) (in step with `v1.3.3`), which builds on [Re3DX+](NOTICE.md), and it adds split-screen, CPU drivers, open roads, custom maps and more.

> [!IMPORTANT]
> - **No game files are included.** This repository holds source code and build tools only: no ROMs, arcade dumps or `menu.bin`. You need your own legal dump of *Wangan Midnight Maximum Tune 3DX+* (Export or Japan).
> - **Switch 1 only.** The Switch version runs on modded V1, V2, Lite and OLED consoles with custom firmware, started through Title Takeover. Nintendo Switch 2 is not supported.

## Platforms

| Platform | Graphics | Good to know |
|---|---|---|
| Linux, Windows, macOS | OpenGL / GLES2 | Keyboard, several gamepads, or a wheel with force feedback |
| Nintendo Switch 1 | `deko3d` (Mesa as a fallback build) | 60 FPS alone and in 4-player split-screen, HD Rumble for each player |
| Android | Vulkan (OpenGL ES as a fallback) | One APK with the game data inside, touch controls, up to 4 gamepads. A separate APK covers 32-bit phones and TV boxes |
| PlayStation 3, PSP (experimental) | RSX / GU | Micro and Mini on PS3, Micro on PSP, from your own data. On a real PSP a race runs at 5 to 15 fps; PS3 waits for a test on a console: [Fura3DXPlus-PS3](https://github.com/FuraHan/Fura3DXPlus-PS3), [Fura3DXPlus-PSP](https://github.com/FuraHan/Fura3DXPlus-PSP) |
| Web browser (experimental) | WebGL 2 | Full, on a PC or a phone, from your own data kept on the device; versus for 2 to 4 players of the same host: [Fura3DXPlus-Web](https://github.com/FuraHan/Fura3DXPlus-Web) |

## Features

### Playing with others

- **Local split-screen for 2 to 4 players:** Versus on one screen, up to 50 km, each player with the full arcade HUD and their own engine, shift and turbo sounds. You can pause at any time, then restart or set up a new race. Tabletop mode turns the views so players can sit across from each other. [How it works](docs/features/LOCAL_MULTIPLAYER.md)
- **LAN and online versus:** PC, Switch and Android race each other, without `ldn_mitm` or Nintendo Switch Online. ZeroTier works too, and a Switch can host over it. Everyone needs the same versus protocol (`VS_BUILD 182`). [How it works](docs/features/CROSSPLATFORM_NET.md)
- **CPU drivers:** they drive real cars with the arcade's physics, and at the top level they are as fast as the ghosts recorded in the game. They attack, block and lean on you, each with its own style and a level from `EASY` to `ACE`. Race them alone in NPC Versus, mix them with people in split-screen, or let them race and watch in spectator mode. [How they drive](docs/features/AI_NPC.md)
- **Races of up to 12 cars** in NPC Versus and split-screen, with up to 4 people and CPUs in the rest. They run at 60 FPS on a Switch. [Big races](docs/features/BIG_LOBBY.md)
- **Team battles:** 2 to 6 teams in the same races, won by points or by the first car, with CPU teammates that let you through. The start order and the cars' parts can be random. [Team battles](docs/features/TEAM_BATTLE.md)

### Roads, maps and packs

- **Open Roam:** drive the stock cities with no route, no goal and no time limit, in either direction.
- **Custom maps:** load open-world maps from `.F3DLC` packs and drive them with the arcade's car physics, by day or night. Make your own from `.obj`, `.glb` or Blender. [Open Roam and maps](docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md)
- **Custom courses:** new routes through the stock cities, or tracks built from scratch with gates, laps and splits. [Courses](docs/features/CUSTOM_COURSES.md)
- **Modded cars:** turn Assetto Corsa mods into car packs with the [Car Converter](https://github.com/FuraHan/Fura3DXPlus-CarConverter), then race them with their own paint, engine sound, dials and up to 10 gears. [Modded cars](docs/features/CUSTOM_CARS.md)
- **DLC Manager:** switch `.F3DLC` packs on and off, or remove them, from `EXTRAS > DLC MANAGER`. [Pack format](docs/features/DLC_SYSTEM.md), [make a map](docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md)
- **Mods:** make liveries, name plates and music packs in the game (`EXTRAS > MODS`), and share them as `.f3mod` files. Super3DX+'s `.s3mod` files work too. [Mods](docs/features/MODS.md)

### Cameras and replays

- **Eight cameras:** arcade chase, dynamic chase, action, mounted, drift, drone, hood (with the mirror) and bumper. `V` changes the camera distance, and a cinematic camera shows the car from four angles when you stand still for a few seconds.
- **Free Cam:** open it from the pause menu to fly around the scene, frozen or moving, with fourteen cameras (drone, helicopter, mounted on the car, a camera path and more), and take photos. [Cameras](docs/features/CAMERA_MODES.md)
- **Replay:** watch the race so far from the pause menu, with a timeline and the Free Cam's cameras. Saving replays to a file is planned. [Replay](docs/features/REPLAY_SYSTEM.md)

### Experimental Lab

Change the size of the cars, grip, power, turning, game speed and traffic, with sliders or presets such as `MICRO RC`, `GIANT CARS` and `ICE DRIFT`. It works in split-screen, against a CPU, in Time Attack and in Free Drive. Lab runs never count towards your records, garage or story progress. [The Lab](docs/features/EXPERIMENTAL_LAB.md)

### From Super3DX+ v1.3.3

Time attack rankings on the course select, the time and music of each story chapter, `STEERING AUTO-CENTER`, an aura whose colour follows how you drive, and your own name plate from the `mods` folder. Rival arrows on the minimap, Gemballa gull wing doors, the `STORY DIALOGUE` option, a bindable right stick, the EXTRAS menu with a car viewer, arcade race wheels and scrolling option pages. Lobbies show live ping, let the host kick a player or make someone else host, and carry on when the host leaves. YACardEmu cards can be imported (`card-import.sh` / `.bat`), and the game can be [built on an Android device](docs/ANDROID_ON_DEVICE.md) in Termux.

## Editions

| Edition | What it is |
|---|---|
| Full | Every feature above |
| Lite | Super3DX+ as it is, with this fork's platform, graphics and network fixes. Installs beside Full |
| Mini | Full with data a sixth of the size, for old Android phones and TV boxes |
| Micro | Lite with Mini's data |

Details and build options: [`EDITIONS.md`](docs/features/EDITIONS.md).

## Requirements

- Your own legal dump of *Wangan Midnight Maximum Tune 3DX+* (Export or Japan): the `main` file and the `data/` folder.
- A PC to build on, with [Python 3.9 or newer](https://www.python.org/downloads/). The setup downloads the rest: a Python environment, Zig for Windows builds, and devkitPro for Switch builds on 64-bit Linux and Windows.
- **Switch:** Atmosphère. Hold `R` while you start a title to open the Homebrew Menu with Title Takeover; Applet Mode is not supported.
- **Android:** a 64-bit (`arm64-v8a`) device with Vulkan 1.1 or OpenGL ES 3. For 32-bit devices, build with `--abi armv7`.

## Download

Every version is on the [releases page](https://github.com/FuraHan/Fura3DXPlus/releases), with what is new in it. Download its **Source code** archive, or clone this repository. Both have the setup, not the finished game: it builds the game from your own dump. On an Android device without a PC, use [Termux](docs/ANDROID_ON_DEVICE.md).

![The Setup app](docs/images/setup-app-build.png)

You already have an earlier Fura3DXPlus or Super3DX+? The app can [take over its converted data, saves and mods](docs/features/EDITIONS.md#taking-over-a-build-you-already-have).

## Build

1. Unpack the source code, or clone this repository.
2. Open the [setup window](docs/features/EDITIONS.md#4-setup-app-toolssetup_gui): `setup-gui.exe` on Windows, `./setup-gui-linux` on Linux, `./setup-gui-macos` on macOS. Choose your game folder, switch on the platforms, press `Build`. `setup.bat` and `./setup.sh` do the same jobs in a text menu. On a Windows PC without Python, start `setup.bat` first: it installs Python.
3. In the text menu, choose what to do:

   | Choice | What it does |
   |---|---|
   | 1 | Converts your game data into `output/data/`. Every platform shares it, so you do this once |
   | 2 | Builds the edition and platforms you pick from the converted data |
   | 3 | Does both |
   | 4 | Checks the build tools and installs what is missing |
   | 5 | Sets or resets your own Switch icon |
   | 6 | Takes the converted data, saves and mods of an earlier build |

The same from the command line:

```bash
# Convert the game data once
python3 setup.py --mode data /path/to/3dxplus_dump --gemballa /path/to/jp_dump

# Build Linux, Switch (.nro) and Android (.apk) from output/data/
python3 setup.py --mode build --platforms linux,switch,android
```

> [!WARNING]
> Keep the program (`Fura3DXPlus`, `Fura3DXPlus.nro` or `Fura3DXPlus.apk`) and `output/data/phys.img` from the same build. If you mix builds, the game crashes with `rc: bad address` when a race starts.

More: [`UNIFIED_SETUP.md`](docs/platforms/UNIFIED_SETUP.md).

## Install and run

- **Linux, Windows, macOS:** start the game from `output/linux/`, `output/windows/` or `output/macos/`. It finds `output/data/` and `output/save/` by itself.
- **Switch:** copy `output/switch/Fura3DXPlus/Fura3DXPlus.nro` and the `output/data/` folder to `sdmc:/switch/Fura3DXPlus/`, then start it from the Homebrew Menu with Title Takeover. [Switch guide](docs/platforms/SWITCH.md)
- **Android:** install `output/android/Fura3DXPlus.apk`. The data is inside, so you don't need `adb`. For a small APK, build with `--no-embed` and push `output/data/` to `/sdcard/Android/data/com.furahan.fura3dxplus/files/wmmt`. The 32-bit build is `Fura3DXPlus-armv7.apk`, which also runs on Android TV. [Android guide](docs/platforms/ANDROID.md)

## Documentation

[`docs/README.md`](docs/README.md) lists every guide. If you want to work on the code, start with [`ARCHITECTURE.md`](docs/ARCHITECTURE.md), [`UI_REFERENCE.md`](docs/dev/UI_REFERENCE.md) and [`MULTIPLATFORM_RULES.md`](docs/dev/MULTIPLATFORM_RULES.md). Plans are in the [roadmap](docs/fura/ROADMAP.md), and past versions in the [changelog](CHANGELOG_FURA.md).

## Credits and license

- Fura3DXPlus: FuraHan
- Nintendo Switch port (Super3DXPlus-NX / NSwitch3DX+): Holymagi, FuraHan
- Super3DX+ and Re3DX+: [smolderyguest](https://github.com/smolderyguest/Super3DXPlus), [Allannn-sudo](https://github.com/Allannn-sudo) and other contributors

Full attributions are in [`NOTICE.md`](NOTICE.md). The code is under the [MIT License](LICENSE).
