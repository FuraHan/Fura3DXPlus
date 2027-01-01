# Build and runtime speed

What was done to make builds and the game faster, what is planned, and what was measured and is not worth doing. First written on 2026-12-18 (after `v1.3.1`). Numbers are from a Linux PC with 16 threads unless it says otherwise; the Switch's are from [`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md).

## Summary

| # | What | Where | State | Gain |
|---|---|---|---|---|
| B1 | `make -j` for Switch | Build | Done | A rebuild after a header change: 28 s to 14 s |
| B2 | `build.py exe` knows which headers a file uses (`-MMD`) | Build | Done | After a change to `collide.h`: 3 files instead of 42 (5 s instead of 8 s) |
| B3 | Android builds only what changed, in parallel | Build | Done | An APK takes 7 s instead of 17 s, and 2 s with nothing changed |
| R1 | Lighter barriers for the `glCopyTexSubImage2D` of every frame | Switch GPU | Built in, off by default (`lean_barriers.txt`). Needs a comparison on a console | 2 full GPU waits less for each copy |
| R2 | One barrier for many texture uploads | Switch loading | Done, always on | About 6k full barriers to 1 on a large DLC map |
| R5 | The course of a local race stays in; a loading page loads after the wait for the screen | Switch loading | Built, to be timed on a console | See R5 below |
| R3 | Loading on a second thread | Switch loading | Planned | Fewer hitches on the way into a race or map |
| R7 | Custom maps load under a page, before the race | Custom maps | Done (after `v1.8.0`), to be tried on a console | Frames over 33 ms in the first 10 s: 11 before, 1 now |
| R6 | No waiting for the graphics card in the menus | Menus | Done (`v1.8.0`) | From the title on: no frame over 16.7 ms, loading done in 2 s |
| R4 | Decode the next screen's pictures early | Menus | Not needed for the main menu | It would save 3 to 5 ms, once |
| A1 | OpenGL ES 2 as a fallback, 32-bit and Android TV APK | Android | Builds, not tested on a device | Runs on 32-bit phones, TV boxes and ES 2 GPUs with vertex array objects |
| A2 | Drawing without vertex array objects | Android ES 2 | Planned | The last ES 2 drivers, without `OES_vertex_array_object` |
| N1 | Remember `getenv()` results | CPU | Not worth it | About 2 µs a frame |
| N2 | Physics of 4 players on several threads | CPU | Not worth it now | Under 2 ms a frame, and 60 FPS is there already |
| N3 | Batched HUD text, culled map pieces, DLC scan | CPU | Was fine already | |

## Build time

### B1. Parallel `make` for Switch (done)
- **Problem:** `switch_build()` in [`build.py`](../../build.py) ran `make` without `-j`, so every `-O3` object compiled one after another.
- **Change:** `make -j<cpu_count>`, on Linux and in MSYS2. The libnx `switch_rules` already write `.d` files, so only the files concerned are built again.
- **Verify:** `touch src/collide.h && time python3 build.py switch` took 28 s before and takes 14 s now. The `.nro` goes to `output/switch/Fura3DXPlus/`.

### B2. Header dependencies for PC builds (done)
- **Problem:** `build_exe()` rebuilt every object when any header in `src/`, `src/phys/` or `platform/sdl2/` was newer than it, zlib included.
- **Change:**
  - C sources compile with `-MMD -MF <obj>.d`. An object is rebuilt only when it is missing, older than its source, or older than a header its `.d` lists (`depfile_deps()`).
  - Objects without a `.d` fall back to the old rule. zlib objects compare only against `third_party/zlib/*.h`.
- **Verify:**

  | Header touched | Files recompiled |
  |---|---|
  | `src/collide.h` | 3 |
  | `src/menu.h` | 3 |
  | `src/gl.h` | 7 |

  - A second run compiles 0 files.
  - Lite (`--lite`) behaves the same way: touching `dlc.h` recompiles 2 files.
- **Limit:** the largest file sets the time after a header change: `menu.c` takes 5.5 s and `app.c` 4.0 s. Splitting `menu.c` (14.8k lines then) would help. It is simple work but touches a lot, so it was put off.

### B3. Android objects (done)
- **Problem:** [`platform/android/build_apk.py`](../../platform/android/build_apk.py) compiled all game sources in one clang call: on one thread, and everything again for every APK.
- **Change:**
  - One object per source in `build/android[-lite]/obj/game/`, compiled in parallel (one worker for each CPU) with `-MMD`, then linked once.
  - `cflags.txt` holds the flags. When they change, for example with `--novk`, everything is built again.
  - `phys_rc.o` handling is unchanged.
- **Verify:** `python3 build.py android --no-embed` twice: 27/27 files (7 s), then 0/27 (2 s). After `touch src/collide.h`, 3/27. Lite: 24/24 files.

## Runtime

### R1. Barriers of the copies in every frame, in `dkgl` (built in, off by default)

- **What was found:** `dkgl_glCopyTexSubImage2D` ([`platform/switch/dkgl.c`](../../platform/switch/dkgl.c)) uses `DkBarrier_Full` before and after the copy. It runs in every frame, for the reflections (`src/render.c`, `glCopyTexSubImage2D(... w, h)`) and the side strips (`src/app.c`, two columns of 1 pixel).
- **Why it costs time:** a full barrier waits until the GPU has done everything before it.
- **The change:** `DkBarrier_Fragments` before the copy (the picture is finished), `DkBarrier_Primitives` with `DkInvalidateFlags_Image` after it (what is drawn next sees the new pixels).
- **To try it:** put an empty `lean_barriers.txt` beside the `.nro`; `main_switch.c` calls `dkgl_set_lean_barriers()`. Without the file the full barriers stay. Steps: [`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md) §5.
- **Risk:** the full barriers came in with the fix for white textures. Compare a `DEBUG_BENCH` run before and after (`build.py switch --debug`, `tools/compare_switch_perf.py`), look for white textures, and make it the default only if all is clean.

### R2. One barrier for texture uploads (done, always on)

- **What was found:** every upload (the copy from a buffer to an image) ended with a `DkBarrier_Full` and flushed the image, descriptor and L2 caches. The big test map has about 6k textures.
- **The change:** `upload_barrier()` only notes that a barrier is due (`upload_pending`). One is sent before the next draw or copy that may read a texture.
- **Why it is always on (2026-12-19):** with a barrier after every upload, for every mip level, the GPU hung while a big test map streamed in: about 1250 waits and L2 flushes in one command list. The system then closed the game, without a `deko3d` error. One texture a frame worked. `lean_barriers.txt` no longer has anything to do with it.

### R3. Loading on a second thread on Switch (planned)
- **What was found:** Android (`platform/android/main_android.c`, `loader()` and `app_loader()`) and macOS load cars and tracks on a second thread. The Switch frontend never starts one, so all loading happens on the main thread.
- **Why it is possible:** the Switch exposes 3 application cores. `dkgl` is not thread-safe, but uploads can be split from work that touches no GL:
  - a worker thread does file reads, zlib decompression and mip generation (`mip_down`);
  - it queues finished images to the main thread;
  - the main thread uploads them between frames.
- **Verify:** the `slow frames` and `hitch` counters of a `DEBUG_BENCH` run while entering races.

### R5. Shorter loading before a local race (built 2026-12-30, to be timed on a console)
- **What was found**, in the log of a Switch: 980 to 1209 frames (20 s and more) from the tuning to the race, twice until the page gave up (`PRE_WAIT_MAX`). Loading a whole city in one go takes about 9 s there.
  - Local Multi and NPC Versus loaded the map again before every race, also the one that was in. A race of one's own never did.
  - `load_step()` first waits for the GPU. On a Switch that is also the wait for the next refresh, about 16 ms. The time counted from the frame's start, so only one step of about 10 ms was left in each frame, and while the tuning is chosen only four steps a second.
- **The change:** `track_use()` keeps the map that is in (every platform). On the Switch a loading page has `LOAD_PAGE_MS` after that wait (20 pictures a second instead of about 40), its small steps go to the GPU together (`LOAD_BATCH_MS`), and the tuning gets a step in every frame.
- **Seen:** on PC and with the Switch build in an emulator the second race in a city has nothing left to load: 3.2 s for the cars coming in.
- **To compare:** `local mp: loaded, N frames, S s after the tuning` in `log.txt`.

### R6. The stutter from the title to the main menu (done, `v1.8.0`)
Found by kaiffu on Windows and Linux. While you are in the menus, `load_step()` loads the cars and maps in the spare time of each frame.

- **What was found** (Intel UHD, a 60 Hz and a 144 Hz screen):
  - Every menu frame waited with `glFinish()` until the graphics card was done, 4.5 ms on average and up to 17 ms. It did so for good, also when nothing was left to load. A card that is slow with the picture alone missed the screen's refresh.
  - On a 144 Hz screen the loading had the time of a 144 Hz frame, although the menus run at 60. So it did 201 steps in the first second, against 4,072 on a 60 Hz screen, and was still busy after 7 s.
- **The change:** `render_gpu_wait()` waits with a limit, the time that the frame has left (`glClientWaitSync`; without it `glFinish()` as before). A late card gets no loading in that frame, but one step every 250 ms at least. With nothing left to load there is no wait. The budget goes by the rate the menus are drawn at. Switch is unchanged: there the wait is also the one for the screen.
- **After it:** at 60 Hz the loading ends in the 2nd second of the main menu, at 144 Hz in the 5th, and the longest frame is 14.6 and 15.4 ms. With a 4K picture, which makes the card as weak as a slower PC's, the late frames went from 2 to 0.
- **Not tried:** Windows on a real PC, and a hard disk. If it still stutters there, `slow menu frame` lines in `log.txt` say what the time went to.
- **The loading thread stays off** on Windows and Linux: under WSLg it stopped the whole game. `MT3DX_LOADER_THREAD=1` tries it.

### R7. Custom maps load before the race (#30)
- **What was found:** the map went up 4 MB a frame while you were already driving. The world was empty at first, the frames were late, and leaving early lost the memory of a half-loaded map.
- **The change:** the loading has a page of its own ([guide](../features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md)). On the Switch the step is still 4 MB a frame, because a whole map at once hung the graphics card (R2).
- **Seen on Linux by script** (GTA's San Fierro): one frame over 33 ms in the first 10 s, before 11. Five launches in a row leave no memory behind. `BACK` frees a half-loaded map.
- **Not tried:** a Switch or a phone. How long the biggest map takes there is not known.

### R4. The next screen's pictures early (not needed for the main menu)
- **What was found:** `texture()` in [`src/anm.c`](../../src/anm.c) reads and zlib-decodes a sprite on its first draw. The first frame of a newly entered screen can therefore decode many sprites.
- **Measured (2026-12-31):** the main menu's take 3 to 5 ms, once.
- **Proposal, if a screen ever needs it:** when `go()` changes screen, decode that screen's sprites ahead of time, within a per-frame time budget.

## Notes for each platform

### PC (Linux / Windows)
- **Measured:** a race on Linux takes 1.1 to 1.3 ms of CPU time a frame (physics, game and GL calls) at 60 FPS. No change to the program is worth its risk here.
- **Hot call counts** (`gprof`, about a 1-minute race; time samples are useless because the game runs off the profiled main thread):
  - `box_distance` ~7.5M (chunk culling)
  - `put_tri` ~2.5M
  - `rc_va_slow` ~1.85M (physics memory slow path)
  - `texture()` ~1.1M
  - `stb_vorbis` decode on the BGM thread.

  Each call is cheap. None of them slows a frame down on PC.
- **A known crash:** on Linux with the NVIDIA driver, quitting after a race can segfault inside `libEGL_nvidia` during SDL teardown. Quitting from the menus is clean.
  - `glFinish` and releasing the context, or deleting it before `SDL_Quit`, only moved the crash.
  - The saves are written by then, so nothing is lost. It was left as it is.
- **Windows** uses the same `src/` code and flags (MinGW `-O2`), so the same numbers are expected.

### Android
- **arm64** (`Fura3DXPlus.apk`): Vulkan via `vkgl.c` by default, with GLES via `--novk`. `phys_rc.c` is built with `-mcpu=cortex-a73`.
- **armv7** (`Fura3DXPlus-armv7.apk`, `--abi armv7`): GLES only.
  - `phys_rc.c` gets `-fno-vectorize -fno-slp-vectorize`, because 32-bit NEON flushes denormals and would break arcade-exact physics.
  - The rest of the engine keeps NEON.
- **Low-end GPUs** (A1): `egl_init()` falls back from ES 3 to ES 2, and from MSAA 4x to none.
  - `render_init()` accepts either `OES_vertex_array_object` or the ES 3 core VAO entry points.
  - A2 is what is left to do. More: [`ANDROID.md`](../platforms/ANDROID.md) §7.
- **Android TV:** the same APKs, through the leanback launcher with a banner. The remote maps OK to A and Menu to START. On devices without a touchscreen, the touch controls are hidden automatically.

### Switch
- **Measured** ([`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md)): drawing about 1.7 ms, physics about 2.7 ms, 60 FPS (4 players: 60.0, 1% low 59.8).
- **What is left:** hitches while loading (R3), and the GPU waits of R1, ready to try with `lean_barriers.txt`.

## Not worth doing, with the numbers

### N1. Remembering `getenv()` in the frame loop
- About 35 `getenv()` calls run in `app_frame_body()` (`src/app.c`), roughly 20 of them uncached.
- A missing-variable `getenv()` takes about 50 ns on this PC (1,000,000 calls, 109 variables set).
- 35 × 50 ns is about 2 µs, 0.01 % of a 16.7 ms frame. On Switch hardly any variables are set, so it is even less.

### N2. The physics of 4 players on several threads
- **Possible:**
  - Each sim already has its own memory image: `rc_ctx` and `rc_mem` are swapped in [`src/phys/rc_runtime.c`](../../src/phys/rc_runtime.c).
  - Making `rc_mem`, `rc_cpu` and `rc_fst` thread-local would let the sims run on different cores.
- **Cost:**
  - Switch builds use `-mtp=soft`, so the thread pointer is read through a function call. Every inlined `VA()` memory access in the 18 MB `phys_rc.c` would pay for it, unless the recompiler (`tools/recomp`) loads the context into a local once per function.
  - The `car.c` statics that "collide across sims" (`car_multi_sim()`) would also have to become per-sim.
- **Gain:** `phys_ms` with 4 players is 1.6 to 2.6 ms on Switch, and the game holds 60.0 FPS (1% low 59.8; [`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md)). It would save 2 ms at most, in a frame that has time to spare.
- **Look at it again** only if the physics is too slow for the Big Lobby (8 to 10 cars, `v1.6.0` in the [`ROADMAP.md`](../fura/ROADMAP.md)).

### N3. Fine as it is
- **HUD text:** `hud_ui_text` batches quads and flushes once (`ui_flush`).
- **Map chunks:** culled by distance and frustum in `src/render.c` (`box_distance` / `box_outside`).
- **DLC scan:** `dlc_scan()` runs only when entering the DLC Manager or on RESCAN, never per frame.
