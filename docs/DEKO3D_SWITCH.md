# Nintendo Switch `deko3d` Graphics Backend (`dkgl`) — Feasibility & Architecture Guide

> **Status: Theoretical / Planned (Dry-Run Verified, Not Yet Integrated)** — Researched and dry-run verified against Fura3DXPlus's full shader set and portable `devkitA64` toolchain without modifying the live Switch Mesa/GLES2 backend. Preserved here for upcoming integration and for other **Super3DX+** forks.

---

## 1. Motivation & Dry-Run Results

The current Nintendo Switch port ([`platform/switch/Makefile`](../platform/switch/Makefile)) draws through Mesa's OpenGL ES 2.0 on `nouveau` (`-lEGL -lGLESv2 -lglapi -ldrm_nouveau` via SDL2/EGL). [`deko3d`](https://github.com/devkitPro/deko3d) is devkitPro's thin, Vulkan-style native Maxwell GPU API for Switch.

A non-destructive dry run was executed against Fura3DXPlus's real shader programs and portable `devkitA64` toolchain:

| Dry-Run Verification | Result | Measured Numbers |
|---|---|---|
| **devkitPro Packages** | **PASS** | `deko3d-0.5.0-1-any.pkg.tar.zst` (`deko3d.h`, `libdeko3d.a`) + `uam-1.1.0-1-x86_64.pkg.tar.xz` |
| **Shader Extraction (`WMMT_DUMP_PROGS`)** | **PASS** | **31 unique shader programs** across Desktop HQ (`30`) and Switch `WMMT_NO_HQ=1` (`21`) modes |
| **GLSL → Maxwell `.dksh` via `uam`** | **31 / 31 PASS (0 failures)** | • Total `.dksh` size (all 62 stages): **`58.8 KB`**<br>• Max `std140` UBO block: **`336 B`** \| Max samplers: **`6`**<br>• Compile speed: avg **`6 ms`**, max **`10 ms`** per stage (~0.37 s total) |
| **AArch64 Compile & Link (`dkgl_proto.c`)** | **PASS** | Compiled and linked against `libdeko3d.a` + `libnx.a` via `aarch64-none-elf-gcc` + `elf2nro` → `dkgl_proto.nro` (`147 KB`) |
| **Library Footprint (deko3d vs Mesa)** | **~10 MB savings** | • `libdeko3d.a`: **`55 KB`** (`56,690 B`)<br>• Mesa (`libEGL.a` + `libglapi.a` + `libGLESv2.a` + `libdrm_nouveau.a`): **`10.08 MB`**<br>• Current `Fura3DXPlus.nro` is `15.6 MB` (`15.1 MB` `.text`) |

### Expected Benefits vs. Limits
- **Where `deko3d` wins big:**
  - **3P / 4P Local Split-Screen:** Draws the 3D scene 3–4× per frame on the same main CPU thread running 3–4 instances of `phys_rc.c`. Eliminating Mesa's per-draw CPU validation/translation overhead frees several milliseconds per frame (reducing or removing the `0.68x`/`0.75x` split-screen draw-range clamp in [`src/app.c`](../src/app.c)).
  - **Binary size & cold startup:** Drops ~9–10 MB of statically linked Mesa from `Fura3DXPlus.nro` and eliminates runtime GLSL compilation micro-stutters (all 31 programs ship precompiled as 58.8 KB of `.dksh`).
  - **Headroom for stock clocks / docked 1080p / `MT3DX_HQ=1`:** Lower CPU overhead leaves more thermal/battery headroom.
- **What `deko3d` will not fix:**
  - Pure CPU time spent inside `phys_rc.c` (recompiled i386 physics) or pure GPU pixel fill-rate saturation if extreme post-processing is enabled.
  - **Recommended pre-integration check:** Enable `MT3DX_PERF=1` on Switch (supported in [`platform/switch/main_switch.c`](../platform/switch/main_switch.c)) to confirm `draw` CPU time vs. `sim` physics time and `glFinish` GPU wait time on hardware.

---

## 2. Planned Architecture: `dkgl.c` (Modeled on Android's `vkgl.c`)

Rather than rewriting the ~32 `glDraw*` call sites across [`src/render.c`](../src/render.c), [`src/hud.c`](../src/hud.c), [`src/anm.c`](../src/anm.c), and [`src/app.c`](../src/app.c), Fura3DXPlus already isolates the entire engine behind a **72-function GLES subset** in [`platform/android/vkgl.h`](../platform/android/vkgl.h) / [`platform/android/vkgl.c`](../platform/android/vkgl.c).

A Switch `platform/switch/dkgl.c` + `platform/switch/dkgl.h` shim wired through `src/gl.h` (`-DWMMT_DK`) keeps all shared engine code untouched and allows toggling Mesa vs. `deko3d` at compile time.

### 2.1 Why `deko3d` Is Simpler Than Vulkan (`vkgl.c`)
Creating the device with:
```c
DkDeviceMaker dm;
dkDeviceMakerDefaults(&dm);
dm.flags = DkDeviceFlags_OriginLowerLeft | DkDeviceFlags_DepthMinusOneToOne;
```
preserves **both** OpenGL's bottom-left framebuffer origin and OpenGL's `[-1, 1]` clip-space depth. That means:
- **No Y-flip specialization constant** (`vkgl_flip_y` is not needed).
- **No front-face winding swap** between offscreen FBOs and the swapchain.
- **No `gl_Position.z` depth remap** in vertex shaders.
- **No Vulkan `VkRenderPass` / `VkPipeline` combinatorial explosions:** `deko3d` binds rasterizer, depth/stencil, color/blend, vertex-attribute, and shader states directly on the command buffer with cheap dirty-bit caching.

### 2.2 Shader Pipeline (`tools/vkglsl.py --dksh` + `uam`)
`tools/vkglsl.py`'s existing `translate()` already converts every engine GLSL ES 1.0 program into a single `std140` uniform block (`binding = 0`) plus fragment samplers (`binding = 1..6`). Adapting it for `uam` requires only:
1. Replace `#version 310 es` with `#version 460`.
2. Strip `set = 0, ` (deko3d uses per-stage binding indices).
3. Omit `vkgl_flip_y` and the `gl_Position.z` remap.
4. Invoke `uam -s vert|frag -o <out>.dksh <in>.glsl` and emit a C table (`dkgl_dksh.c`, ~59 KB total) keyed by the exact same 64-bit FNV-1a `prog_key` hash as `vkgl_spv.c`.

### 2.3 Core `dkgl.c` Subsystems (~2,500–3,000 lines)
1. **Device, Queue & Swapchain (`nwindowGetDefault()`):**
   - Double-buffered (`FB_N = 2` or `3`) `DkImageFormat_RGBA8_Unorm` color targets (`UsageRender | UsagePresent | HwCompression`) + shared `DkImageFormat_Z24S8` depth/stencil.
   - Replaces `SDL_GL_CreateContext` / `SDL_GL_SwapWindow` in `platform/switch/main_switch.c` while keeping SDL2 audio/input (or libnx `pad*` + SDL audio).
2. **Per-Frame CPU-Writable Rings (Fence-Guarded):**
   - `cmd_mem[FB_N]` (`1 MiB` command memory per frame slot),
   - `ubo_mem[FB_N]` (`4 MiB` bump-allocated `DK_UNIFORM_BUF_ALIGNMENT`-aligned `std140` uniform ring fed by `glUniform*`),
   - `vtx_mem[FB_N]` (`8 MiB` transient vertex/index ring for client-side arrays and `glBufferSubData`).
3. **Static Buffers, Textures & Descriptor Heaps:**
   - Persistent `DkMemBlock` pool for static VBOs/IBOs (`glBufferData`) and textures (`RGBA8`, `RGB565`, `R8`, **ASTC** compressed textures via `glCompressedTexImage2D`, plus `glGenerateMipmap` blits).
   - Image descriptor table (`DkImageDescriptor`) + sampler descriptor table (`DkSamplerDescriptor`) bound once per frame (`dkCmdBufBindImageDescriptorSet` / `dkCmdBufBindSamplerDescriptorSet`), with `glBindTexture` + `glTexParameter*` resolving to cheap handle writes.
4. **Offscreen FBOs & Barriers:**
   - Supports `LOCAL_VP[4]` split-screen viewports, fake flare/bloom passes, and shadow targets via `dkCmdBufBindRenderTarget` + `dkCmdBufBarrier(DkBarrier_Fragments, DkInvalidateFlags_Image)` before sampling an FBO color attachment as a texture.
5. **Switch Platform Invariants:**
   - **System Applets (`swkbd`, `hidLaShowControllerSupport`):** Call `dkQueueWaitIdle(D.queue)` before launching any Horizon OS overlay applet and reset frame delta `last = now_s()` afterward.
   - **Docked ↔ Handheld Resize:** Listen for `AppletHookType_OnOperationMode` (`1280×720` ↔ `1920×1080`), wait idle, recreate swapchain/depth images, and call `app_resize()`.
   - **Deferred Deletion:** Queue deleted textures/buffers/FBOs into a per-slot retire list freed only after `dkFenceWait(&D.fence[slot], -1)`.

---

## 3. Planned Integration & Fork Porting Checklist

1. **Toolchain (`platform/switch/build_switch.py`, `docs/SWITCH.md`):**
   - Add `deko3d` to `LIBS_PKGS` and `uam` to `LINUX_PKGS` in `build_switch.py` (and document `pacman -S deko3d uam` in `docs/SWITCH.md`).
2. **Shader Build Step (`tools/vkglsl.py`, `build.py`):**
   - Add `dksh` table mode to `tools/vkglsl.py` producing `platform/switch/dkgl_dksh.c` (generated, gitignored like `vkgl_spv.c`).
3. **Backend Implementation (`platform/switch/dkgl.h`, `platform/switch/dkgl.c`, `src/gl.h`):**
   - Wire `#ifdef WMMT_DK` in `src/gl.h` and `src/render.c` (`gl_compile_program` → `dkgl_program`) mirroring `#ifdef WMMT_VK`.
4. **Switch Frontend (`platform/switch/main_switch.c`, `platform/switch/Makefile`):**
   - Add optional `USE_DEKO3D=1` (initially opt-in, then default once hardware-verified) switching `-lEGL -lGLESv2 -lglapi -ldrm_nouveau` to `-ldeko3d`.
   - Bypass `SDL_WINDOW_OPENGL` / `SDL_GL_CreateContext` when `WMMT_DK` is active and present via `dkgl_present()`.

---

## 4. Verification Plan (When Implemented)

1. **Build Verification:**
   - `python3 build.py switch` builds cleanly with zero warnings and links without Mesa (`Fura3DXPlus.nro` shrinks from ~15.6 MB to ~6 MB).
2. **Visual Parity (Real Switch Hardware — Do Not Rely on Emulators Alone):**
   - Verify menus (`anm.c` 2D sprites, transparency, scissor), 3D car garage & dress-up parts, race sky/headlights/sparks/trails/mirrors, ASTC textures, and `MT3DX_HQ=1` bloom.
   - Verify **2P / 3P / 4P Local Split-Screen** (`LOCAL_VP[4]` FBOs, HUD per viewport, pause menu overlay).
   - Verify **docked ↔ handheld** hot-swap and **`swkbd` / `hidLaShowControllerSupport`** applets return cleanly with no GPU hang.
3. **Performance Comparison (`MT3DX_PERF=1`):**
   - Compare `perf.log` (`draw` ms, `sim` ms, `gpu wait` ms, slow-frame count) between Mesa and `deko3d` builds on 1P Wangan, 1P C1 (`MT3DX_HQ=1`), and 4P Local Split-Screen.
