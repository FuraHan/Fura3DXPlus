# Optimization Audit (Build Time & Runtime)

**Status legend:** **Implemented & Verified** · **Theoretical / Planned** (feasible, needs work and/or hardware testing) · **Not worthwhile (with proof)**

Audit date: 2026-12-18 (after `v1.3.1`). Numbers were measured on a 16-thread Linux desktop unless noted. The Switch runtime figures come from [`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md).

---

## Summary

| # | Item | Area | Status | Gain |
|---|---|---|---|---|
| B1 | Parallel `make -j` for Switch | Build | **Implemented & Verified** | Header-touch rebuild 28 s → **14 s** |
| B2 | Real header dependency tracking (`-MMD`) in `build.py exe` | Build | **Implemented & Verified** | Touching `collide.h`: 42 → **3** files recompiled (8 s → 5 s) |
| B3 | Incremental, parallel Android native build | Build | **Implemented & Verified** | APK build 17 s → **7 s** cold, **2 s** with nothing changed |
| R1 | Narrower deko3d barriers in per-frame `glCopyTexSubImage2D` | Switch GPU | **Implemented, off by default** (`lean_barriers.txt`), awaiting hardware A/B | Removes 2 full GPU pipeline drains per copy, every frame |
| R2 | Batched barrier after texture uploads | Switch load time | **Implemented, off by default** (`lean_barriers.txt`), awaiting hardware A/B | ~6k → 1 full barrier when loading a large DLC map |
| R3 | Background loader thread on Switch | Switch load hitches | **Theoretical / Planned** | Fewer hitches when entering races / maps |
| R4 | Pre-warm menu sprites of the next screen | Menu hitches | **Theoretical / Planned** | Removes the first-frame zlib decode on screen entry |
| A1 | GLES 2 context fallback + armv7 / Android TV APK | Android low-end | **Implemented** (builds verified, device untested) | Runs on 32-bit phones, TV boxes, ES 2-only GPUs with VAO ext |
| A2 | No-VAO render path | Android ES 2 | **Theoretical / Planned** | Covers the last ES 2 drivers without `OES_vertex_array_object` |
| N1 | Caching per-frame `getenv()` | CPU | **Not worthwhile** | ~2 µs per frame |
| N2 | Parallel physics sims in 4P split-screen | CPU | **Not worthwhile now** | < 2 ms per frame, already locked 60 FPS |
| N3 | HUD text batching, chunk culling, DLC scan I/O | CPU | Already done | — |

---

## Build time

### B1 — Parallel Switch `make` (Implemented & Verified)
- **Problem:** `switch_build()` in [`build.py`](../../build.py) ran `make` without `-j`, so every `-O3` object compiled one after another.
- **Change:** `make -j<cpu_count>` on both the Linux and MSYS2 paths. The libnx `switch_rules` already generate `.d` dependency files, so only affected files rebuild.
- **Verify:** `touch src/collide.h && time python3 build.py switch` → 28 s before, 14 s after. The `.nro` is staged to `output/switch/Fura3DXPlus/`.

### B2 — Header dependencies for desktop builds (Implemented & Verified)
- **Problem:** `build_exe()` marked **every** object stale when any header in `src/`, `src/phys/` or `platform/sdl2/` was newer than it, zlib included.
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
- **Limit:** wall time after a header change is bounded by the single largest file: `menu.c` takes 5.5 s and `app.c` 4.0 s. Splitting `menu.c` (14.8k lines) into several translation units would cut this further. It is a mechanical refactor, possible but invasive, and deferred.

### B3 — Android native objects (Implemented & Verified)
- **Problem:** [`platform/android/build_apk.py`](../../platform/android/build_apk.py) compiled all game sources in **one** clang call. That is single-threaded and recompiles everything on every APK build.
- **Change:**
  - One object per source in `build/android[-lite]/obj/game/`, compiled in parallel (thread pool, one worker per CPU) with `-MMD` staleness, then one link step.
  - A `cflags.txt` key forces a full rebuild when flags change, for example `--novk`.
  - `phys_rc.o` handling is unchanged.
- **Verify:** `python3 build.py android --no-embed` twice → 27/27 files (7 s), then 0/27 (2 s). After `touch src/collide.h`, 3/27. Lite: 24/24 files.

---

## Runtime (needs Switch hardware testing)

### R1 — Per-frame copy barriers in `dkgl` (Implemented, off by default)
- **Evidence:** `dkgl_glCopyTexSubImage2D` ([`platform/switch/dkgl.c`](../../platform/switch/dkgl.c)) issues `DkBarrier_Full` **before and after** the blit.
- **Who calls it:** it runs every frame from the reflection copy (`src/render.c`, `glCopyTexSubImage2D(... w, h)`) and the side-strip copy (`src/app.c`, two 1-pixel columns).
- **Why it costs:** a full barrier waits for all prior GPU work, so each copy serializes the frame.
- **Proposal:**
  - Before the blit, `DkBarrier_Fragments` (the render target is finished).
  - After it, `DkBarrier_Primitives` with `DkInvalidateFlags_Image`, so later draws see the new texels.
- **Risk:** these full barriers were added as part of the white-texture fix, which is still unverified on hardware ([`HANDOVER.md`](../../HANDOVER.md)). Narrow them only after that fix is confirmed, and compare a `DEBUG_BENCH` run (`build.py switch --debug`, `tools/compare_switch_perf.py`) before and after.

### R2 — Upload barriers (Implemented, always on)
- **Evidence:** the texture upload path (the buffer-to-image copy used for uploads) ends with `DkBarrier_Full` plus an image, descriptor and L2 invalidate. The GTA SA full map has ~6k textures, so that is ~6k pipeline drains during loading.
- **Proposal:** record a `pending_upload` flag and emit **one** barrier in `sync_state_before_draw()`, before the next draw or blit that may read a texture.
- **Verify:** load time of a large `.F3DLC` map, and no white textures.
- **Now always on (2026-12-19):** the full barrier after each upload (every mip level of every texture) hung the GPU when a GTA SA map streamed in: about 1250 drains plus L2 flushes in one command list, then the system closed the game with no deko3d error. One texture a frame worked. `upload_barrier()` now always defers; `lean_barriers.txt` only switches R1.

**R1 status** (R2 is always on, see above): implemented behind a runtime toggle, so it can be A/B tested on hardware without a rebuild:
- Put an empty `lean_barriers.txt` next to the `.nro`. `dkgl_set_lean_barriers()` is called from `main_switch.c`.
- How the toggle works: the copy uses Fragments/Primitives barriers.
- With the file absent, the copy keeps the old full barriers.
- Steps: [`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md) §5. Make it the default only after a clean A/B.

### R3 — Switch background loader (Theoretical / Planned)
- **Evidence:** Android (`platform/android/main_android.c`, `loader()` → `app_loader()`) and macOS load cars and tracks on a second thread. The Switch frontend never starts one, so all loading happens on the main thread.
- **Why it is possible:** the Switch exposes 3 application cores. `dkgl` is not thread-safe, but uploads can be split from work that touches no GL:
  - a worker thread does file reads, zlib decompression and mip generation (`mip_down`);
  - it queues finished images to the main thread;
  - the main thread uploads them between frames.
- **Verify:** the `slow frames` and `hitch` counters of a `DEBUG_BENCH` run while entering races.

### R4 — Menu sprite pre-warm (Theoretical / Planned)
- **Evidence:** `texture()` in [`src/anm.c`](../../src/anm.c) reads and zlib-decodes a sprite on its first draw. The first frame of a newly entered screen can therefore decode many sprites.
- **Proposal:** when `go()` changes screen, decode that screen's sprites ahead of time, within a per-frame time budget.

---

## Per-build runtime notes

### PC (Linux / Windows)
- **Measured:** a race on Linux costs **1.1–1.3 ms CPU per frame** (physics + game + GL submission) at a vsync-locked 60 FPS. The desktop build is not CPU-bound, and no runtime change is worth its risk there.
- **Hot call counts** (`gprof`, about a 1-minute race; time samples are useless because the game runs off the profiled main thread):
  - `box_distance` ~7.5M (chunk culling)
  - `put_tri` ~2.5M
  - `rc_va_slow` ~1.85M (physics memory slow path)
  - `texture()` ~1.1M
  - `stb_vorbis` decode on the BGM thread.

  All of them are already cheap per call. None of them is a frame-time problem on PC.
- **Known issue (not an optimization):** on Linux with the NVIDIA driver, quitting *after a race* can segfault inside `libEGL_nvidia` during SDL teardown. Quitting from the menus is clean.
  - Tried: `glFinish` + releasing the context, or deleting it before `SDL_Quit`. Both only moved the crash.
  - It happens after saves are written, so no data is lost. Left as is.
- **Windows** uses the same `src/` code and flags (MinGW `-O2`), so the same numbers are expected.

### Android
- **arm64** (`Fura3DXPlus.apk`): Vulkan via `vkgl.c` by default, with GLES via `--novk`. `phys_rc.c` is built with `-mcpu=cortex-a73`.
- **armv7** (`Fura3DXPlus-armv7.apk`, `--abi armv7`): GLES only.
  - `phys_rc.c` gets `-fno-vectorize -fno-slp-vectorize`, because 32-bit NEON flushes denormals and would break arcade-exact physics.
  - The rest of the engine keeps NEON.
- **Low-end GPUs** (A1): `egl_init()` falls back from ES 3 to **ES 2**, and from MSAA 4x to none.
  - `render_init()` accepts either `OES_vertex_array_object` or the ES 3 core VAO entry points.
  - A2 (no-VAO path) is the remaining gap. Details are in [`ANDROID.md`](../platforms/ANDROID.md) §7.
- **Android TV:** the same APKs, through the leanback launcher with a banner. The remote maps OK to A and Menu to START. On devices without a touchscreen, the touch controls are hidden automatically.

### Switch
- **Measured** ([`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md)): draw ~1.7 ms + physics ~2.7 ms, locked at 60 FPS (4P: 60.0 / 59.8 1% low).
- **What remains:** load-time hitches (R2, R3) and GPU pipeline drains (R1). R1 is ready to A/B test with `lean_barriers.txt`; R2 is always on.

---

## Not worthwhile (with proof)

### N1 — Caching `getenv()` in the frame loop
- About 35 `getenv()` calls run in `app_frame_body()` (`src/app.c`), roughly 20 of them uncached.
- A missing-variable `getenv()` costs **~50 ns** on this desktop: measured over 1,000,000 calls with 109 environment variables.
- 35 × 50 ns ≈ **2 µs per frame**, which is 0.01 % of a 16.7 ms frame. The Switch environment is nearly empty, so it is cheaper there.
- Caching them would add code for no measurable gain.

### N2 — Running 4P physics sims on parallel threads
- **Possible:**
  - Each sim already has its own memory image: `rc_ctx` and `rc_mem` are swapped in [`src/phys/rc_runtime.c`](../../src/phys/rc_runtime.c).
  - Making `rc_mem`, `rc_cpu` and `rc_fst` thread-local would let the sims run on different cores.
- **Cost:**
  - Switch builds use `-mtp=soft`, so the thread pointer is read through a function call. Every inlined `VA()` memory access in the 18 MB `phys_rc.c` would pay for it, unless the recompiler (`tools/recomp`) loads the context into a local once per function.
  - The `car.c` statics that "collide across sims" (`car_multi_sim()`) would also have to become per-sim.
- **Gain:** measured `phys_ms` in 4P is **1.6–2.6 ms** on Switch, and 4P already holds **60.0 FPS with a 59.8 FPS 1% low** ([`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md)). At most ~2 ms would be saved per frame that is not CPU-bound.
- **Revisit** only if Big Lobby (8–10 cars, [`ROADMAP.md`](../fura/ROADMAP.md) Phase 6) makes physics the bottleneck.

### N3 — Already optimal
- **HUD text:** `hud_ui_text` batches quads and flushes once (`ui_flush`).
- **Map chunks:** culled by distance and frustum in `src/render.c` (`box_distance` / `box_outside`).
- **DLC scan:** `dlc_scan()` runs only when entering the DLC Manager or on RESCAN, never per frame.
