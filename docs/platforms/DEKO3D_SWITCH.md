# The Switch renderer (`deko3d`, `dkgl`)

**Status:** works and measured on a real Switch. It has been the default since `v1.1.0` (`USE_DEKO3D ?= 1`). The older Mesa renderer (OpenGL ES 2.0, `nouveau`) can still be built for development (`USE_DEKO3D=0`, `python3 build.py switch --mesa`).

## 1. Measured: Mesa against `deko3d`

On a real Switch, handheld at `1280×720`, 25 s for each scene after 120 frames of warm-up, `Fura3DXPlus-debug.nro` against `Fura3DXPlus-dk-debug.nro`:

| | 1P, C1 inbound (`1p_c1_ai`), Mesa | `deko3d` | 4P, Wangan (`4p_wangan_split`), Mesa | `deko3d` |
|---|---|---|---|---|
| Average FPS | 60.0 | 60.0 | 30.0 to 42.5 | 60.0 |
| 1% low FPS | 49.2 to 50.5 | 59.7 | 26.5 to 35.1 | 59.8 |
| Drawing on the CPU (`draw_ms`) | 13.00 to 13.20 ms | 1.69 to 1.72 ms (7.7× faster) | 19.56 to 28.51 ms | 5.93 to 6.34 ms (3.1 to 4.5× faster) |
| Physics (`phys_ms`) | 2.43 to 2.60 ms | 2.72 to 2.77 ms | 2.83 to 3.66 ms | 1.63 to 2.56 ms |
| Swap (`swap_ms`) | 0.34 to 0.36 ms | 11.98 to 12.06 ms (waits for the screen) | 0.36 to 0.38 ms | 7.59 to 8.94 ms (waits for the screen) |
| Slow frames (over 17.5 ms) | 33 to 34 (2.4 to 2.5%) | 0 to 1 (0.0 to 0.1%) | 631 to 944 (100.0%) | 0 to 2 (0.0 to 0.1%) |
| Hitches (over 25 ms) | 1 | 0 | 98 to 630 (10 to 99.8%) | 0 |
| Odd physics steps | 0 | 0 | 388 to 631 | 0 |
| Size of the NRO | 15.0 MB | 9.9 MB (34% smaller) | 15.0 MB | 9.9 MB |

The debug build has other races and another length since `v1.7.3` ([`BENCHMARK.md`](../features/BENCHMARK.md)): do not compare its numbers with this table.

With Mesa, 83 to 89% of the CPU's frame time went into turning OpenGL calls into GPU commands (`nouveau`, on the Cortex-A57), while the GPU was nearly idle. `deko3d` takes the same drawing down to between a third and an eighth of that, so 4 players run at 60 FPS too.

## 2. What is different

| Area | Mesa (`-DWMMT_EGL`) | `deko3d` (`-DWMMT_DK`, default) |
|---|---|---|
| Libraries | `libEGL`, `libGLESv2`, `libglapi`, `libdrm_nouveau` through SDL2 (about 10 MB) | [`platform/switch/dkgl.c`](../../platform/switch/dkgl.c) and `libdeko3d.a` (55 KB), with empty EGL functions so that no Mesa code is linked |
| Shaders | Compiled on the Switch, which stutters the first time something is drawn | All 56 programs are compiled ahead by [`tools/vkglsl.py`](../../tools/vkglsl.py) `dksh` and `uam` into `platform/switch/dkgl_dksh.c` (105 KB, 8-byte aligned) |
| Window | `SDL_INIT_VIDEO`, `SDL_CreateWindow(SDL_WINDOW_OPENGL)`, `SDL_GL_SwapWindow()` | None of `SDL_INIT_VIDEO` / `SDL_CreateWindow`. `dkgl` takes `nwindowGetDefault()` with `dkSwapchainCreate` (two buffers, `RGBA8_Unorm` and `Z24S8`) |
| Coordinates and depth | OpenGL's | `DkDeviceFlags_OriginLowerLeft \| DkDeviceFlags_DepthMinusOneToOne` keeps OpenGL's lower left origin, winding and `[-1, 1]` depth, so no shader changes |
| RGB565 textures | Mesa sees to it | `DkImageFormat_RGB565_Unorm` has red and blue the other way round from `GL_UNSIGNED_SHORT_5_6_5`. A `DkImageSwizzle` (`Blue, Green, Red, One`) puts it right in hardware |
| Cube maps | A cube with faces of two sizes reads black, as OpenGL says | New image memory holds leftovers of older pictures. Nagoya's first reflection cube has one 128-pixel face among 64s (the arcade's own data): each change of size made a new image, the faces before it were lost, and the road showed blue noise. Since `v1.7.3` `cube_upload()` in [`render.c`](../../src/render.c) gives such a cube as black, on every platform |
| Texture and buffer memory | Mesa's | Parts of large `DkMemBlock` slabs (`16 MiB` for buffers, `32 MiB` for images), and a ring for each frame, guarded by a fence: commands (`2 MiB`), uniforms (`4 MiB`), vertices and uploads (`24 MiB`) |
| Drawing off screen | Mesa's framebuffers | `dkCmdBufBindRenderTarget` with `DkBarrier_Fragments \| DkInvalidateFlags_Image`. The colour goes to a texture (`color_tex`) or a renderbuffer (`color_rbo`, also `GL_RGB565`), depth to `Z24S8` |
| Docking | `SDL_WINDOWEVENT_SIZE_CHANGED` | Asks `appletGetOperationMode()` (`1280×720` or `1920×1080`), then `dkgl_resize()` and `app_resize()` |
| System screens (`swkbd`, controller order) | The EGL context | `dkgl_wait_idle()` before `swkbdShow` and `hidLaShowControllerSupport`, so that the GPU is at rest |
| Black level pass (`lv_present`) | An optional shader pass in `main_switch.c` | Left out under `WMMT_DK`; the picture goes straight to the screen |
| Start video (`movie.c`) | A shader compiled at run time | Its shader is made ahead like the others since `v1.7.3`. Before, it was missing and the video was black, with sound |

## 3. Why Mesa can still be built

It is for developers (`USE_DEKO3D=0` / `--mesa`), not a second release:

- **It costs little.** `src/` is written for GLES2 anyway, for PC and Android. Only about 40 lines of `#ifdef WMMT_DK` in [`main_switch.c`](../../platform/switch/main_switch.c) and the [`Makefile`](../../platform/switch/Makefile) are for the choice.
- **It shows whose bug it is.** With a new shader, a `--mesa` build tells you whether the shader is wrong, or `dkgl.c`, or a missing entry in `tools/vkprogs/`.
- **Players don't carry it.** `Fura3DXPlus.nro` links `libdeko3d.a` only (9.9 MB).

## 4. Build and measure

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

> **A new shader:** add the dump of every new `gl_compile_program()` shader to `tools/vkprogs/`. `tools/vkglsl.py dksh` then compiles it into `platform/switch/dkgl_dksh.c`, and `tools/vkglsl.py table` compiles it for Vulkan on Android.

## 5. The `lean_barriers.txt` test

**Status:** built in, off by default, waiting for a comparison on a real Switch.

- **Turn it on:** put an empty `lean_barriers.txt` beside the `.nro` (`sdmc:/switch/Fura3DXPlus/`) or in its `save/` folder. Delete it to go back. `log.txt` says `dkgl: lean barriers ON` or `off`.
- **What it changes** (`dkgl_set_lean_barriers()` in `platform/switch/dkgl.c`): `glCopyTexSubImage2D`, which runs every frame for the reflections and the side strips, waits with `DkBarrier_Fragments` before the copy and `DkBarrier_Primitives` after it, instead of `DkBarrier_Full` both times.
- **What it no longer changes:** texture uploads (`glTexImage2D`, `glTexSubImage2D`, `glCompressedTexImage2D`). Since 2026-12-19 they always share one full barrier before the next draw, copy or read-back, because one for each upload hung the GPU on big maps ([`OPTIMIZATION.md`](../dev/OPTIMIZATION.md), R2).
- **How to compare:**
  - Run the `--debug` build twice, without and with the file, and compare the CSVs with `tools/compare_switch_perf.py`.
  - Look for white textures, missing reflections and flicker.
  - If all is well it can become the default ([`OPTIMIZATION.md`](../dev/OPTIMIZATION.md), R1).
