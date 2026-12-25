# Rules for code that runs on every platform

Read this before you change menus, controls, multiplayer or rendering. `src/` is shared by PC, Switch, Android and any later platform, so it must not assume a keyboard or a fast disk. A frontend says what its platform has through the flags in `app.h`.

1. **Input (`app_pad_only`, `app_pad_pair_row`):**
   - **PC (`platform/sdl2/main_sdl.c`):** a keyboard and several gamepads (`KB + PAD`, `KB ONLY`, `PAD ONLY`).
   - **Handhelds and consoles (`platform/switch/main_switch.c` and later ones):** call `app_pad_only(1)`. Local Multi then gives `P1` pad 1, shows its name instead of a choice in the `1P CONTROLLER` row, and takes controller slots `0..3` as `1P..4P` through `app_input_p`, `app_axis_p` and `app_rumble_p`.
   - **A controller screen of the system's own** (on Switch `hidLaShowControllerSupport`): call `app_pad_pair_row(1)` and ask `app_pad_pair_req(&min, &max)` on the main thread. `PAIR CONTROLLERS` then shows in the Local Multi setup and in Options.
2. **Pause always works.** `1P`'s `START` (`+`) and `P` on the keyboard must pause a Local Multi race and reach `CONTINUE`, `RESTART`, `NEW RACE` and `EXIT`, also when only CPUs drive (`humans == 0`).
3. **Split-screen on slow hardware.** A frame may take longer than 16.7 ms, and writing a log may stall the SD card.
   - Step the physics with the clamped fractional accumulator in `local_race_frame()`.
   - Keep loggers made for one car out with `car_multi_sim()`.
   - Shorten the draw distance of several views on a weak GPU (`#ifdef __SWITCH__`).

Back to [`AGENTS.md`](../../AGENTS.md).
