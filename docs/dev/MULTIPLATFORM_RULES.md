# Multi-Platform Adaptation Rules (PC vs Handheld / Console / Future Platforms)

Whenever adding or changing menus, controls, multiplayer, or rendering, **adapt cleanly across PC, handheld/console (Switch), and future platforms** using capability flags in `app.h` (never hardcode PC-only assumptions like keyboards in shared `src/`):

1. **Input Capability Flags (`app_pad_only`, `app_pad_pair_row`):**
   - **PC (`platform/sdl2/main_sdl.c`):** Supports keyboard + multi-pad (`KB + PAD`, `KB ONLY`, `PAD ONLY`).
   - **Handheld / Console (`platform/switch/main_switch.c` and future console ports):** Must call `app_pad_only(1)` so Local Multi locks P1 to Pad 1, hides PC-only `P1 INPUT` keyboard rows, and maps physical controller slots `0..3` directly to `1P..4P` via `app_input_p` / `app_axis_p` / `app_rumble_p`.
   - **Native Controller Pairing:** Platforms with a system controller pairing/grip-order UI (e.g., Switch `hidLaShowControllerSupport`) call `app_pad_pair_row(1)` and poll `app_pad_pair_req(&min, &max)` on the main thread; this exposes `PAIR CONTROLLERS` in both **Local Multiplayer Setup** and **Options**.
2. **Always-Available Pause (Including Full-CPU Mode):**
   - `1P` / controller `START` (`+`) and keyboard `P` must ALWAYS be able to pause Local Multi races (even when `humans == 0` / Full-CPU) and navigate the Pause menu (`CONTINUE` / `RESTART` / `NEW RACE` / `EXIT`).
3. **Platform-Aware Split-Screen Pacing & Diagnostics:**
   - Never assume 16.7 ms locked desktop performance or fast NVMe log writes in multi-viewport Local Multi. Use the drift-free clamped fractional accumulator in `local_race_frame()`, guard single-instance network/camera debug loggers (`car_multi_sim()`) so they never collide across sims or stall SD-card I/O, and scale split-screen draw range appropriately on constrained handheld GPUs (`#ifdef __SWITCH__`).

Back to [`AGENTS.md`](../../AGENTS.md).
