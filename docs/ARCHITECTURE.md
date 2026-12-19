# Architecture

## The idea

The arcade game's car physics and race logic are **statically recompiled** from its i386 `main` to C
(`tools/recomp`), so they behave bit for bit as in the arcade. Everything around them (rendering, menus, HUD, sound,
input, saves) is ours, written from reverse engineering. This project keeps that split and makes it explicit, so the same
game runs on several targets.

```
            +--------------------------------------------------------------+
 your copy  | tools/ (Python): read `main` and data/ once, write tables,    |
 of the     |   the recompiled physics (phys_rc.c) and the converted assets  |
 game  ---> |   (data/), per build of the game                              |
            +------------------------------+-------------------------------+
                                           |
            +------------------------------v-------------------------------+
            | src/  platform-neutral C: physics glue (car.c), race and menu |
            |   logic, HUD, render, sound mixing. Talks to the platform     |
            |   through gl.h (GLES2), sound.h and app.h                     |
            +------------------------------+-------------------------------+
                                           |
            +------------------------------v-------------------------------+
            | platform/<target>/  window + GL context, audio output, input, |
            |   storage paths, the main loop:  android/ now; sdl2/ next     |
            |   (one backend for PC, Raspberry Pi and, later, the web)      |
            +--------------------------------------------------------------+
```

## Builds of the game

The executable differs between regions, so addresses differ. Three mechanisms keep the code build-independent:

1. **Python tools** wrap every hard-coded arcade address in `A(...)` (`tools/wmmtaddr.py`). It looks the address up in
   `tools/addrs/<build>.json`, chosen by the MD5 of the `main` being read (`$WMMT_MAIN`); an unknown build gets the Japan
   addresses unchanged. New tool code must follow this.
2. **C code** names game state as `RCA(98028e4)` and recompiled functions as `f_898317c` (Japan names). The generated
   `src/phys/rc_addr.h` (`tools/recomp/mkrcaddr.py`) maps them to the current build's addresses and also derives the
   memory layout (image, heap, stack) from the image bounds.
3. **The tables** are made by `tools/mkaddrmap.py` from the two executables (shared named symbols as anchors, checked
   against the bytes; PLT stubs matched by imported function name). That is needed only once per new build; the table is
   a list of numbers and is what is committed, not the executables.

Only **one build's generated files** live in a tree at a time (`src/*db.h`, `src/phys/*`, `tools/*.json`... all
git-ignored). `tools/dev/compare_builds.sh` makes a clean copy per build when two have to be compared.

## Where the platform line is, and what comes next

Today `src/` still has iOS and EGL conditionals from Re3DX+ (`__APPLE__`, `WMMT_EGL`, `WMMT_VK`) and Android's code lives
in `platform/android/` (entry point, the Vulkan-under-GLES layer `vkgl.c`, AAudio, the Java shell). The next step is to
turn the implicit boundary into an explicit small interface and add `platform/sdl2/`:

- video: create a GLES2 context at 640x480, swap, and (Pi) set a 480i KMS mode;
- audio: a PCM callback, with the device chosen and re-chosen at run time (USB DAC first, HDMI fallback);
- input: gamepads through SDL's GameController layer, turned into **actions** (steer, throttle, brake, shift, menu
  navigate/confirm/back) so the menus no longer depend on touch events;
- storage: where profiles and settings go (SD card or an external drive).

That interface is deliberately about a dozen functions. If it grows past what the Android and SDL2 backends need, it is
too big.

## Platform capability adaptation (PC, handheld/console, and future targets)

Shared engine code in `src/` must remain platform-neutral and adapt its UI and behavior through explicit capability
hooks in `src/app.h` rather than assuming a desktop PC keyboard or display:

- **Input capabilities:** Desktop frontends (`platform/sdl2/main_sdl.c`) expose keyboard + controller options
  (`KB + PAD`, `KB ONLY`, `PAD ONLY`). Console and handheld frontends (`platform/switch/main_switch.c` and future
  portable/console ports) call `app_pad_only(1)` to lock P1 to Pad 1, hide keyboard-only UI rows, and route physical
  controller slots `0..3` directly to `1P..4P` via `app_input_p`, `app_axis_p`, and `app_rumble_p`.
- **Native system controller pairing:** Frontends whose OS provides a controller grip/order pairing applet (such as
  Nintendo Switch `hidLaShowControllerSupport`) call `app_pad_pair_row(1)` and poll `app_pad_pair_req(&min, &max)` on
  the main loop thread, automatically surfacing `PAIR CONTROLLERS` in Local Multiplayer Setup and Options.
- **Window / display capabilities:** Registered the same way (`app_window_row`, `app_aspect_row`, `app_pc_row`,
  `app_frame_lock_row`, `app_firewall_row`, `app_loader_row`).
- **Unified output layout (`output/`):** Data conversion runs once into `output/data/` (`build-info.json` tracks
  region and Gemballa state). Platform builds stage binaries only into `output/<platform>/` (`linux`, `windows`,
  `macos`, `switch/Fura3DXPlus`) without duplicating `output/data/`.

## Custom Feature & Platform Guides (For Fork Porting)

See [`docs/README.md`](README.md) for the complete documentation index:

- **Features (`docs/features/`):**
  - [Fura3DXPlus Lite (`-DFURA_LITE`) & Rust Setup GUI (`v1.3.1`)](features/LITE_EDITION_AND_SETUP_GUI.md)
  - [Open Free Roam & Custom `.F3DLC` Open-World Maps (`v1.3.0`)](features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md) (§1a: overriding recompiled functions through `RC_ENTRY` / `rc_fn.h`)
  - [Local Split-Screen Multiplayer (2P–4P)](features/LOCAL_MULTIPLAYER.md)
  - [Experimental Lab (`v1.2.0`)](features/EXPERIMENTAL_LAB.md)
  - [Custom Camera Modes, Stationary Cinematic Cam & Free Cam](features/CAMERA_MODES.md)
  - [Replay](features/REPLAY_SYSTEM.md)
  - [DLC Courses: custom routes and tracks](features/CUSTOM_COURSES.md)
  - [Fura DLC Kit (planned)](features/DLC_KIT.md)
  - [Cross-Platform DLC System (`.F3DLC`)](features/DLC_SYSTEM.md)
  - [Custom Music & Multi-Track DLC BGM](features/CUSTOM_BGM.md)
  - [Tactical AI Racers & NPC Versus](features/AI_NPC.md)
  - [Cross-Platform Online & LAN Versus (Switch ↔ PC / Android)](features/CROSSPLATFORM_NET.md)
- **Platforms (`docs/platforms/`):**
  - [Unified Multi-Platform Setup & Shared `output/` Layout](platforms/UNIFIED_SETUP.md)
  - [Nintendo Switch 1 Port, Icon & Runtime Hardening](platforms/SWITCH.md)
  - [Nintendo Switch `deko3d` Backend (`dkgl`, Default)](platforms/DEKO3D_SWITCH.md)
  - [Android Support & Tabletop Face-to-Face Split-Screen](platforms/ANDROID.md)
- **Performance:** [Optimization Audit (build time & runtime)](dev/OPTIMIZATION.md)
- **Multi-platform rules:** [PC vs handheld/console adaptation](dev/MULTIPLATFORM_RULES.md)

## Conventions

- Generated or game-derived files are never committed (see `.gitignore`, `NOTICE.md`).
- Long scripts have time limits, logs, and stop at the first failure with a message; they end by saying DONE or FAILED.
- A claim that something works rests on output that was read, not on an exit code.
