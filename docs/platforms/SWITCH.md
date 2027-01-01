# Fura3DXPlus on Nintendo Switch

`platform/switch/` builds `Fura3DXPlus.nro` for the Nintendo Switch 1 (engine in step with Super3DX+
`v1.3.2`). It is made with devkitA64, libnx, `deko3d` and switch-sdl2; Mesa (`switch-mesa`) is only for
`--mesa` development builds ([`DEKO3D_SWITCH.md`](DEKO3D_SWITCH.md)).

The Switch has its own frontend, `main_switch.c`. It handles split-screen for 1 to 4 controllers with CPU
drivers, the console's own controller screen (`hidLaShowControllerSupport`), HD Rumble for each player and
a clock boost through `clkrst` that `sys-clk` can still override. Menus show the Switch's button names. `nxport.h`
and `include/sys/mman.h` fill in what the system lacks.

> **Status:** tested on a real Switch with the Export (English) game. The Japan (JPN) game has not been tried
> on Switch; if you do, please report problems.

## 1. Installing a prebuilt NRO (no build needed)

If you have a prebuilt `Fura3DXPlus.nro`, copy it into `sdmc:/switch/Fura3DXPlus/`
beside your own converted `data/` folder. The program holds only our
code and no game data. You must make the converted `data/` folder
yourself from your own legally obtained dump; see
[Section 4](#4-install-on-the-sd-card) for the exact layout.

## 2. What you need to build it yourself

**64-bit Linux and Windows:** nothing but Python. The setup downloads devkitPro (the
Switch compiler and its libraries, about 500 MB unpacked) into `platform/switch/.devkitpro/`.
You need no installer, no MSYS2 and no administrator rights.

**macOS, other Linux computers, or your own devkitPro:**

1. Install devkitPro: <https://devkitpro.org/wiki/Getting_Started/devkitPro>
2. Install the Switch compiler and libraries (in devkitPro's MSYS2 shell on Windows the
   command is `pacman`, without `sudo`):

   ```bash
   sudo dkp-pacman -S switch-dev switch-sdl2 switch-mesa switch-zlib switch-curl
   ```

3. On Linux and macOS, set `DEVKITPRO`:

   ```bash
   export DEVKITPRO=/opt/devkitpro
   ```

**Everywhere:** the build needs tables and physics made from **your own** dump
(`src/phys/phys_rc.c`, `src/cardb.h` and others). The setup makes them. By hand, on a
computer that has already run the setup:

```bash
python build.py refresh "<your 3DX+ dump folder>"
```

No game data goes into the NRO.

## 3. Build

### Option A: the setup (recommended)

Run `./setup.sh` on Linux or macOS, `setup.bat` on Windows, or `python3 setup.py`:

```bash
./setup.sh                                      # Interactive menu (Data only / Build platform(s) / Both / Tools)
python3 setup.py --mode build --platforms switch # Build Switch NRO only (reuses shared output/data/)
./scripts/setup-switch.sh                       # Shortcut for the Switch build command above
```

The converted game data goes to `output/data/`, once for all platforms, and the program to
`output/switch/Fura3DXPlus/Fura3DXPlus.nro`. Copy both into `sdmc:/switch/Fura3DXPlus/` on the SD card.

### Option B: only the NRO

```bash
make -C platform/switch
# or, from the project root:
python build.py switch
```

On 64-bit Linux and Windows without devkitPro, `python3 build.py switch`
(or `python3 platform/switch/build_switch.py`) downloads it into
`platform/switch/.devkitpro/`. `python3 platform/switch/build_switch.py clean-dkp`
deletes it again.

On Windows the build needs neither MSYS2 nor `make`: `build_switch.py` starts the
compiler itself, with the files and options from `platform/switch/Makefile`. If you
have devkitPro in `C:\devkitPro` with all the Switch packages, it uses that one. Only
`--debug` and `--mesa` still go through devkitPro's own MSYS2 shell.

The result is:

```text
platform/switch/Fura3DXPlus.nro
```

The build target name (`TARGET`) and the installed folder are both
`Fura3DXPlus`, so the file keeps its name when copied into the homebrew folder.

## 4. Install on the SD card

### Step A: make the converted data on a PC

The NRO does not contain the game. You first need the converted `data/`
folder, made from your own legally obtained dump (a folder containing `main`
and `data/`):

```bash
python build.py data "<your 3DX+ dump folder>"
# or, if you already converted it before:
python build.py refresh "<your 3DX+ dump folder>"
```

That creates a `data/` folder in the project root (`menu.bin` must be inside it,
about 2.95 GB / 1,890 files for the Export build). This is the folder that goes
on the Switch. The dump's own `data/` folder and the `main` file do not.

### Step B: copy this exact layout to the SD card

```text
sdmc:/switch/
└── Fura3DXPlus/
    ├── Fura3DXPlus.nro       ← compiled NRO
    ├── data/                 ← the whole converted data folder from the PC
    │   ├── menu.bin
    │   ├── cars/
    │   ├── sound/
    │   ├── ...
    └── save/                 ← created automatically on first launch
```

You can rename the folder or the `.nro`, or put both
somewhere else on `sdmc:/`, for example `sdmc:/switch/wmmt3dx/`. Keep
`data/` beside the `.nro` (or inside `sdmc:/switch/<any_folder>/data/` for emulators
like Ryujinx where `argv[0]` has no SD path). If `data/menu.bin` is missing, the game
writes the reason to `save/log.txt` beside the `.nro` and exits.

### Step C: start the game

- Put the SD card back in the Switch and launch **Fura3DXPlus** from the
  Homebrew Menu.
- Menus use touch; racing uses a Pro Controller or Joy-Con through SDL.
- Press **HOME** to return to the Homebrew Menu.
- `save/` holds cards, settings and the log. Back it up before replacing the
  NRO if you want to keep progress.

Never upload your dump, converted `data/`, or `save/` folder. The released NRO
contains only this project's code, so it can be shared on its own.

## 5. Controls

The buttons are named as on the console (`A` is the right one, `B` the lower one). You can change all of them
in **CONTROLS**; they are saved in `save/bindings`.

| Switch | In menus | In a race |
| :--- | :--- | :--- |
| `A` | OK | Gas (on / off) |
| `B` | Back | Brake (on / off) |
| `ZR` | | Gas (trigger) |
| `ZL` | Back | Brake (trigger) |
| `R` | | Shift up |
| `L` | | Shift down |
| `Y` | View / change screen | Camera |
| `X` | | Flash the headlights |
| `+` | Start / OK | Pause |
| `-` | View / change screen | Camera |
| Left stick, D-pad | Move | Steer left and right (D-pad up / down also shifts) |
| Touchscreen | Tap the buttons | Touch controls, with `--hud touch` |

### Versus over LAN and online

Switch, Linux, Windows, macOS and Android race each other. It uses the console's normal network (UDP sockets, `bsd:u` and `nifm`), so you need neither Nintendo Switch Online nor `ldn_mitm`, and it works with Atmosphère's DNS MITM and Exosphère on. Every machine must have the same `VS_BUILD` (182). There are three ways to connect:

- **LAN:** the same Wi-Fi or phone hotspot. Games show up by themselves.
- **Online:** `HOST ONLINE` opens a port with UPnP and shows a 15-digit room code.
- **A relay server:** `python3 tools/vs_server.py [port]`. It works behind CGNAT and mobile hotspots, and keeps the clocks in step with `PING` / `PONG`.

On `ONLINE VERSUS`, press `X` or tap the address box for the console's keyboard (`swkbd`). It takes an IPv4 address, `host:port`, a host name or a room code. How it works, and how to port it: [`CROSSPLATFORM_NET.md`](../features/CROSSPLATFORM_NET.md).

## 6. Performance, clocks and limits

- **Start it with Title Takeover** (hold `R` while you start an installed title) or a forwarder. Applet Mode does not give the game enough memory.
- **Clock boost (`clkrst`):** at the start `main_switch.c` asks for the highest official clocks (1785 MHz CPU, 768 MHz GPU or else 460.8 MHz, 1600 MHz memory) and closes `clkrst` again at once, so `sys-clk` and other overlays can still change them. The old clocks come back when you quit.
- **Graphics:** `deko3d` (`dkgl.c`, 56 `.dksh` shader programs compiled ahead) runs at 60 FPS alone and with 4 players, and makes the NRO about 5 MB smaller ([`DEKO3D_SWITCH.md`](DEKO3D_SWITCH.md)). `--mesa` (`USE_DEKO3D=0`) builds the old `switch-mesa` renderer.
- **Mods:** liveries, name plates and music packs. The console has no file window, so the game lists the files of `mods/files/` on the SD card, and songs have to be `.ogg` ([`MODS.md`](../features/MODS.md#nintendo-switch)). Not run on a console yet.
- **Title ID (NACP):** `0100F4A03D000000` (also `PresenceGroupId`, `SaveDataOwnerId` and `LocalCommunicationId0`; `AddOnContentBaseId` is `0100F4A03D001000`). Lite has `0100F4A03D000001`.
- **Icon:**
  - Horizon OS and Sphaira's forwarders need a 256×256 baseline JPEG (JFIF, 8-bit RGB, not progressive) under 128 KB.
  - The default is [`platform/switch/icon.jpg`](../../platform/switch/icon.jpg), a white `F3` with a red glow on black, free of trademarks.
  - For your own, run `python3 setup.py --icon <image.png|jpg|webp>` (or `build.py switch --icon <image>`). It crops the picture to the middle and saves it as `output/switch/custom_icon.jpg`, which git ignores. `--icon default` goes back.

## 7. What Horizon OS needs (`platform/switch/`)

| What | How | Why |
|---|---|---|
| 8 MB stack for the main thread | `u32 __nx_main_thread_stack_size = 8 * 1024 * 1024;` (`main_switch.c`) | The recompiled `phys_rc.c` calls very deep |
| Clock boost | `nx_boost_clocks_init()` / `nx_boost_clocks_restore()` with `clkrst` | Holds 60 FPS, leaves `sys-clk` in charge, puts the clocks back on exit |
| No log lines for missing files | `--wrap=fopen` asks `stat()` before it looks for a file to read, and blocks `perf.log` | Horizon OS and Ryujinx log each miss (`ServiceFs OpenFile failed (202)`), and writing to the SD card stalls |
| Safe saves | `--wrap=rename` removes the target before `rename()`; `recover_stranded_tmp_saves()` | On Horizon OS `rename()` fails when the file exists (`EEXIST`). A `.tmp` save left behind is picked up again |
| Log kept in memory first (64 KB) | `setvbuf(stderr, log_buf, _IOFBF, 65536)` to `<save_dir>/log.txt` | A line written to the FAT32 card in each frame would stall it |
| Button names | `--wrap=bind_name` / `--wrap=bind_axis_name`, and SDL's A / B order is detected (`PAD_SWAP`). `pad_kind_now()` looks each frame at the controller 1P used last | The Controls menu and the Free Cam show `A/B/X/Y/L/R/ZL/ZR/+/-` as on the console. One Joy-Con held sideways: `SL`, `SR`, and in the Free Cam four dots with one lit. Its `+` or `-` pauses, as `+` does elsewhere, and its stick press is the camera (`nx_code()` swaps the two, for each controller by itself). It has no `L`, `R` or second stick, so what needs them has no hint |
| HD Rumble for each player | `nx_rumble_init()` / `nx_rumble_send_p(0..3, lo, hi)` | Works on 4 controllers: handheld, Pro, two Joy-Con or one |
| Finding the data folder | Takes quotes off `argv[0]`, ignores `.nro` arguments, looks through `sdmc:/switch/*/data` (not `super3dx*`) | Works from hbmenu, Sphaira's forwarders, renamed folders and Ryujinx |
| Random numbers | libnx's `randomGet()` under `#ifdef __SWITCH__` (`src/net.c`) | Horizon OS has no `/dev/urandom` |

## 8. Publishing a fork

Keep the source tree source-only: keep the MIT license, `NOTICE` and credits,
and never commit the converted `data/`, the arcade dump, generated game-derived
sources, an APK, or any binary containing game data. A separately built NRO that
contains only this project's code can be attached to a GitHub Release as a
convenience, with the install steps above and a clear note that users must
supply their own converted data.
