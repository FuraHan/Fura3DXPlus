# Nintendo Switch `deko3d` Graphics Backend (`dkgl`)

> **Status: Implemented & Hardware-Verified (Default Switch Backend as of v1.0.0)** — Replaces Mesa OpenGL ES 2.0 (`nouveau`) as the default Nintendo Switch renderer (`USE_DEKO3D ?= 1`), with Mesa preserved as a compile-time developer fallback (`USE_DEKO3D=0` / `python3 build.py switch --mesa`).

---

## 1. Real Nintendo Switch Hardware Benchmarks (Mesa vs. `deko3d`)

Measured on real Nintendo Switch hardware (handheld `1280×720`, 25 s per scenario with 120-frame warmup excluded, using `Fura3DXPlus-debug.nro` vs. `Fura3DXPlus-dk-debug.nro`):

| Metric | 1P C1 Inbound (`1p_c1_ai`) — Mesa | 1P C1 Inbound (`1p_c1_ai`) — **`deko3d`** | 4P Split-Screen (`4p_wangan_split`) — Mesa | 4P Split-Screen (`4p_wangan_split`) — **`deko3d`** |
|---|---|---|---|---|
| **Avg FPS** | `60.0 FPS` | **`60.0 FPS`** | `30.0 – 42.5 FPS` | **`60.0 FPS` (Locked!)** |
| **1% Low FPS** | `49.2 – 50.5 FPS` | **`59.7 FPS`** (+9.2 FPS) | `26.5 – 35.1 FPS` | **`59.8 FPS`** (+24.7–33.3 FPS!) |
| **Draw / GL CPU (`draw_ms`)** | `13.00 – 13.20 ms` | **`1.69 – 1.72 ms`** (**7.7× faster**) | `19.56 – 28.51 ms` | **`5.93 – 6.34 ms`** (**3.1×–4.5× faster**) |
| **Physics CPU (`phys_ms`)** | `2.43 – 2.60 ms` | `2.72 – 2.77 ms` | `2.83 – 3.66 ms` | `1.63 – 2.56 ms` |
| **GPU Swap (`swap_ms`)** | `0.34 – 0.36 ms` | `11.98 – 12.06 ms` (VSync wait) | `0.36 – 0.38 ms` | `7.59 – 8.94 ms` (VSync wait) |
| **Slow Frames (`> 17.5 ms`)** | `33–34` (`2.4–2.5%`) | **`0–1` (`0.0–0.1%`)** | `631–944` (`100.0%`) | **`0–2` (`0.0–0.1%`)** |
| **Severe Hitches (`> 25 ms`)** | `1` | **`0`** | `98–630` (`10–99.8%`) | **`0`** |
| **Odd Physics Steps** | `0` | **`0`** | `388–631` | **`0`** |
| **NRO Binary Size** | `15.0 MB` | **`9.9 MB`** (**-5.1 MB / -34%**) | `15.0 MB` | **`9.9 MB`** |

### Key Takeaway
Under Mesa GLES2, **83%–89% of CPU frame time** was spent translating OpenGL ES 2.0 draw calls inside Mesa `nouveau` on Cortex-A57, starving 4P Split-Screen down to 30–42 FPS while the GPU itself was nearly idle. Switching to native Maxwell `deko3d` cuts CPU draw overhead by **3.1×–7.7×**, delivering **locked 60.0 FPS (59.8 FPS 1% low, zero hitches, zero odd physics steps)** even in 4-player split-screen!

---

## 2. All Architectural & Behavioral Differences (Mesa vs. `deko3d`)

| Area | Legacy Mesa GLES2 (`-DWMMT_EGL`) | Native `deko3d` (`-DWMMT_DK`, Default) |
|---|---|---|
| **Graphics Stack** | `libEGL` + `libGLESv2` + `libglapi` + `libdrm_nouveau` via SDL2/EGL (`~10 MB` static libs) | [`platform/switch/dkgl.c`](../../platform/switch/dkgl.c) + `libdeko3d.a` (`55 KB`) + dead-code EGL stubs so Mesa is completely omitted |
| **Shader Compilation** | Runtime GLSL ES 1.0 compilation on Switch CPU (causes first-draw stutters) | All **51** shader programs precompiled ahead-of-time via [`tools/vkglsl.py`](../../tools/vkglsl.py) `dksh` + `uam` into `platform/switch/dkgl_dksh.c` (`99.6 KB`, 8-byte aligned) |
| **Window / Swapchain** | `SDL_INIT_VIDEO` + `SDL_CreateWindow(SDL_WINDOW_OPENGL)` + `SDL_GL_SwapWindow()` | Skips `SDL_INIT_VIDEO` / `SDL_CreateWindow`; `dkgl` owns `nwindowGetDefault()` directly via `dkSwapchainCreate` (double-buffered `RGBA8_Unorm` + `Z24S8`) |
| **Coordinate & Depth Space** | Native OpenGL | `DkDeviceFlags_OriginLowerLeft \| DkDeviceFlags_DepthMinusOneToOne` — preserves OpenGL bottom-left origin, winding, and `[-1, 1]` clip depth with **zero** Y-flip or shader remaps |
| **RGB565 Textures** | Handled by Mesa | Maxwell `DkImageFormat_RGB565_Unorm` has inverted R/B bit order vs. `GL_UNSIGNED_SHORT_5_6_5`; `dkgl.c` applies a zero-cost hardware `DkImageSwizzle` (`Blue, Green, Red, One`) |
| **Texture / Buffer Memory** | Managed by Mesa | Sub-allocated from GPU-cached `DkMemBlock` slabs (`16 MiB` buffer slabs, `32 MiB` image slabs) + fence-guarded per-frame command (`2 MiB`), UBO (`4 MiB`), and transient vertex/staging (`24 MiB`) rings |
| **Offscreen FBOs & Renderbuffers** | Mesa FBOs | `dkCmdBufBindRenderTarget` + `DkBarrier_Fragments \| DkInvalidateFlags_Image` supporting both texture (`color_tex`) and renderbuffer (`color_rbo`, including `GL_RGB565`) color attachments + `Z24S8` |
| **Docked ↔ Handheld Resize** | `SDL_WINDOWEVENT_SIZE_CHANGED` | Polls `appletGetOperationMode()` (`1280×720` ↔ `1920×1080`) → `dkgl_resize()` + `app_resize()` |
| **System Applets (`swkbd` / Grip Order)** | EGL context | Calls `dkgl_wait_idle()` before `swkbdShow` / `hidLaShowControllerSupport` so the GPU is quiescent |
| **Black-Level Post-Pass (`lv_present`)** | Optional GLSL FBO blit in `main_switch.c` | Bypassed under `WMMT_DK` (renders directly to swapchain with zero extra FBO copy) |
| **Attract Movie (`movie.c`)** | Runtime GLSL shader | Runtime `glCreateShader` calls are stubbed under `WMMT_DK` (gameplay/menus/garage/races unaffected) |

---

## 3. Should Mesa Be Kept as a Compile-Time Option?

**Decision: Yes — keep Mesa as a compile-time developer fallback (`USE_DEKO3D=0` / `--mesa`), NOT as a second shipped release binary.**

- **Near-zero maintenance cost:** All shared engine code (`src/`) already maintains GLES2 for Linux, Windows, macOS, and Android. The Switch Mesa fallback is only ~40 lines of `#ifdef WMMT_DK` in [`platform/switch/main_switch.c`](../../platform/switch/main_switch.c) and [`platform/switch/Makefile`](../../platform/switch/Makefile).
- **Reference oracle for new shaders & features:** When adding future shaders (e.g., Custom Cars, Custom Routes, Power-Up 3D pickups), building `--mesa` provides an instant Switch visual reference to distinguish game-shader bugs from `dkgl.c` / missing `tools/vkprogs/` shader entries.
- **Zero cost to release users:** The default `Fura3DXPlus.nro` links only `libdeko3d.a` (`9.9 MB`) with zero Mesa code included.

---

## 4. Build & Benchmark Commands

```bash
# Default Switch release build (native deko3d, ~9.9 MB, Title ID 0100F4A03D000000):
python3 build.py switch

# Separate debug/benchmark build (deko3d, 180-deg flipped icon, Title ID 0100F4A03D00DC00):
python3 build.py switch --debug

# Legacy Mesa GLES2 fallback builds (developer reference):
python3 build.py switch --mesa
python3 build.py switch --mesa --debug

# Analyze or compare Switch benchmark CSVs from sdmc:/switch/Fura3DXPlus/save/:
python3 tools/compare_switch_perf.py bench_mesa.csv bench_deko3d.csv
```

> **Note for adding new shaders:** Any new `gl_compile_program()` shader added to `src/` must have its dump added to `tools/vkprogs/` so `tools/vkglsl.py dksh` precompiles it into `platform/switch/dkgl_dksh.c` (and `tools/vkglsl.py table` precompiles it for Android Vulkan).

---

## 5. Lean Barriers A/B Toggle (`lean_barriers.txt`)

**Status:** **Implemented, off by default**. Awaiting a hardware A/B test.

- **Turn it on:** put an empty `lean_barriers.txt` beside the `.nro` (`sdmc:/switch/Fura3DXPlus/`) or in its `save/` folder. Delete the file to go back. `log.txt` says `dkgl: lean barriers ON` or `off`.
- **What it changes** (`platform/switch/dkgl.c`, `dkgl_set_lean_barriers()`):
  - Texture uploads (`glTexImage2D`, `glTexSubImage2D`, `glCompressedTexImage2D`) mark **one** pending full barrier. It is flushed once before the next draw, copy, blit, mipmap generation or read-back, instead of a full GPU drain after every upload.
  - `glCopyTexSubImage2D` (every frame: the reflections and the side strips) waits for `DkBarrier_Fragments` before the blit and `DkBarrier_Primitives` after it, instead of two `DkBarrier_Full` drains.
- **How to compare:**
  - Run the `--debug` benchmark build twice, without and with the file, then compare the CSVs with `tools/compare_switch_perf.py`.
  - Also compare the load time of a large `.F3DLC` map.
  - Check for regressions: white textures, missing reflections, flicker.
  - If it is clean, it can become the default. See [`OPTIMIZATION.md`](../dev/OPTIMIZATION.md) R1 and R2.

