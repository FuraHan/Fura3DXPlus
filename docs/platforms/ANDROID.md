# Android Support & Tabletop Face-to-Face Local Split-Screen — Architecture & Fork Porting Guide

**Status:** Implemented & Verified (Linux, Nintendo Switch, and Android `arm64-v8a` Vulkan APK)

This guide documents **Fura3DXPlus**'s **Android (`arm64-v8a`, Vulkan via `vkgl.c` + GLES3 fallback, AAudio)** build pipeline, **Tabletop Face-to-Face Local Split-Screen** (`2P` vertical `±90°`, `3P`/`4P` `180°` top-row flip), per-seat resizable built-in touch controls + `TOUCH GAS: AUTO`, multi-touch & 4-gamepad input routing, and how to port these pieces into other **Super3DX+** forks.

---

## 1. Platform Overview & Target Hardware

| Component | Implementation | Notes |
|---|---|---|
| **Architecture & API** | `aarch64-linux-android28` (`arm64-v8a`), Android 9+ | Built directly with Android SDK (`aapt2`, `d8`, `zipalign -P 16`, `apksigner`) and NDK Clang — no Gradle required. |
| **Graphics Backend** | Vulkan via [`platform/android/vkgl.c`](../../platform/android/vkgl.c) (default) or OpenGL ES 3 (`--novk`) | Translates `src/` GLES2 calls to Vulkan using precompiled SPIR-V shaders from [`tools/vkprogs/`](../../tools/vkprogs/). |
| **Audio** | Low-latency **AAudio** (`main_android.c`) + sample-accurate OGG loop via [`platform/sdl2/bgm.c`](../../platform/sdl2/bgm.c) | Avoids Android `MediaPlayer` loop gaps; `--embed` automatically skips duplicate `.m4a` files when `.ogg` exists (saving ~150 MB). |
| **Physics Determinism** | `-ffp-contract=off -DRC_FPT=double` on both `phys_rc.c` and `libwmmt.so` | Matches Linux and Nintendo Switch builds for deterministic cross-platform LAN/Online races. |
| **Package & Keystore** | Default package `com.furahan.fura3dxplus`, label `Fura3DXPlus`, keystore `.super3dx/android/debug.keystore` | Persistent debug keystore allows installing updated APKs directly over previous builds without wiping saves. |

### Reference Device Ergonomics

| Device | Resolution (Landscape) | 2P Tabletop Per-Player Size | 4P Tabletop Per-Player Size | Recommended Setup |
|---|---|---|---|---|
| **Xiaomi Pad 7** (11.2", 3:2, 144 Hz) | `3200 × 2136` | `2136 × 1600` (**exact 4:3** arcade ratio!) | `1600 × 1068` (3:2) | 2P vertical face-to-face or 4P 2×2 tabletop (`TOUCH GAS: MANUAL` or `AUTO`) |
| **Poco X5 Pro 5G** (6.67", 20:9, 120 Hz) | `2400 × 1080` | `1080 × 1200` (9:10) | `1200 × 540` (best with Bluetooth pads) | 2P vertical face-to-face with `TOUCH GAS: AUTO` (2-finger steering + brake) |

---

## 2. Tabletop Face-to-Face Split-Screen (`SCREEN LAYOUT: TABLETOP`)

Controlled by `G.menu.local_tabletop` in **`MENU_LOCAL_SETUP`** (`SCREEN LAYOUT: STANDARD / TABLETOP`), defaulted to `TABLETOP` on Android via `app_tabletop_default(1)` and selectable on **all platforms** (Android, Linux, Windows, macOS, Switch):

| Players | `STANDARD` Layout | `TABLETOP` Face-to-Face Layout |
|---|---|---|
| **2P** | Left (`1P`, `0°`) / Right (`2P`, `0°`) | **Vertical Face-to-Face:** Right half (`1P`, **`+90° CCW`**) and Left half (`2P`, **`-90° CW`**). Standing the tablet/phone vertically places `1P` upright at the bottom and `2P` inverted at the top, with both horizons meeting at the center divider. |
| **3P** | Top-Left (`1P`), Top-Right (`2P`), Bottom-Center (`3P`) — all `0°` | Bottom-Left (`1P`, `0°`), Bottom-Right (`2P`, `0°`), Top-Center (`3P`, **`180°`**). |
| **4P** | 2×2 Grid — all `0°` | Bottom row (`1P`, `2P`) upright **`0°`**, Top row (`3P`, `4P`) rotated **`180°`**. |

### Zero-New-Shader Rotated FBO Architecture (`src/app.c`)

Because `vkgl.c` uses precompiled SPIR-V shaders from `tools/vkprogs/`, Tabletop rotation reuses `SIDES.prog` (already compiled in `tools/vkprogs/f22b572c681136be.txt`) with `uDy = 0.0f` and `aShade = 1.0f`:

1. **`split_viewport_ex(n, p, tabletop, fb_w, fb_h, &vx, &vy, &vw, &vh, &rot_deg)`** returns the destination OpenGL viewport and rotation angle (`0`, `180`, `+90`, `-90`).
2. **Zero overhead when `rot_deg == 0`:** Upright seats (all of `STANDARD` mode, plus bottom seats in 3P/4P Tabletop) render directly to the default framebuffer (`0`).
3. **Per-seat offscreen FBO (`LOCAL_VP[4]`):** Each rotated seat gets its own RGBA8 texture + `GL_DEPTH24_STENCIL8` (`0x88F0`) renderbuffer (avoiding Vulkan read-after-write hazards within a single command buffer), sized `(rw, rh) = (vh, vw)` for `±90°` or `(vw, vh)` for `180°`.
4. **Proper non-mirrored UV mapping (`local_vp_blit`):** Because `vkgl.c` preserves OpenGL bottom-left row orientation on offscreen FBO textures (`vkgl.c` lines 3–7), the same proper-rotation UV tables (`det = +1`) work identically across Vulkan, GLES3, Switch, and Desktop GL — applied to **all 4 split-screen phases** (Car Select, Map Vote, Tune, and Race).
5. **Shared Center `||` Pause Button:** In Tabletop race mode, a center `||` Pause button sits at the viewport intersection (replacing each seat's individual top-bar pause icon) so any player can pause without giving up outer corner space.

---

## 3. Resizable Built-In Touch Controls, `TOUCH GAS: AUTO` & Multi-Touch Routing

Rather than creating a separate touch UI, Fura3DXPlus reuses the built-in touch buttons in [`src/hud.c`](../../src/hud.c) (`HUD_STYLE_TOUCH`):

- **Per-seat touch state isolation ([`src/hud.h`](../../src/hud.h), [`src/hud.c`](../../src/hud.c)):** Moved `SHIFT_ID[2]` / `SHIFT_FLASH[2]` into `hud_state` (`shift_id[2]`, `shift_flash[2]`) and added `hide_touch_keys`, `hide_pause_key`, `auto_gas`, and `local_split`. CPU viewports set `hide_touch_keys = 1` so they display clean arcade gauges with no buttons.
- **Viewport-proportional resizing (`local_key_k` + `hud_wide_layout`):**
  - `local_key_k(rw, rh, n_players)` computes per-viewport button scale (`~1.05` on Pad 7 2P 4:3, `~1.15` on Pad 7 4P 3:2, `~0.84` on Poco X5 Pro 2P 9:10) so left steering and right pedal/shift groups never overlap even on tall 20:9 phone halves.
  - `hud_wide_layout()` scales `HUD_K`, `SHIFT_K`, `CLUSTER_X`, `SHIFT_X`, and top keys proportionally when `edge < 0` (`HUD_STYLE_TOUCH`).
- **`TOUCH GAS: MANUAL / AUTO` (`m->local_auto_gas`):** Holds full throttle (`in->throttle = 1.0f`) whenever brake is not pressed, visually lighting the throttle button while active — ideal for 2-finger phone play on Poco X5 Pro 5G.
- **Multi-touch pointer locking (`app_touch` in [`src/app.c`](../../src/app.c)):** Tracks up to 16 simultaneous fingers (`LOCAL_PTR[16]`). On `TOUCH_BEGAN`, each finger ID is locked to the viewport under it (or triggers the center `||` Pause button), inverse-rotated by `-rot_deg` into that seat's upright `1024 × 768` space, and forwarded to `menu_touch(&G.local_menu[seat], ...)` or `hud_touch(&G.local_hud[seat], ...)` with matching `hud_wide(v_edge, local_key_k(...))`.

---

## 4. Multi-Gamepad, Software Keyboard & Crossplay on Android

- **Up to 4 Bluetooth / USB Gamepads ([`MainActivity.java`](../../platform/android/java/com/wmmt/port/MainActivity.java), [`main_android.c`](../../platform/android/main_android.c)):** Assigns each `InputDevice` ID to slots `0..3` (`padSlot`), publishes controller names via `nativePadInfo` → `app_set_pad_info()`, routes buttons/axes to `app_input_p` / `app_axis_p`, and drives per-controller vibration via Android 12+ `VibratorManager` (`rumbleP`, falling back to device vibrator on slot `0`).
- **Capability Flags (`start_game()`):** Calls `app_pad_only(1)`, `app_tabletop_default(1)`, and `app_vs_kbd_row(1)`.
- **Online Versus Address Input (`showVsKeyboard`):** Pressing `VIEW` / tapping the address row in `ONLINE VERSUS` opens a native Android `AlertDialog` with an `EditText` for typing an IP, `hostname:port`, or room code (`nativeVsSetAddr` → `app_vs_set_addr()`).
- **Cross-Platform LAN & Online:** Android uses the same `VS_BUILD 174` protocol and `-ffp-contract=off` physics as Linux, Windows, macOS, and Nintendo Switch (see [`CROSSPLATFORM_NET.md`](../features/CROSSPLATFORM_NET.md)).

---

## 5. Building & Installing the Android APK

### Prerequisites
- **Android SDK** with `build-tools >= 35`, an Android platform (`platforms/android-34+`), and an NDK (`ndk/`). Auto-detected from `$ANDROID_HOME`, `$ANDROID_SDK_ROOT`, or `~/Android/Sdk`.
- **JDK 17+** (`javac` and `keytool`). Auto-detected from `$JAVA_HOME` or `PATH`.
- Shared converted game data in `output/data/` and generated C sources (`python3 setup.py --mode data <arcade_dump>`).

### Build Commands
```bash
# Self-contained standalone APK (embeds output/data/ — install directly on phone/tablet, no adb needed)
python3 setup.py --mode build --platforms android --embed
# Output: output/android/Fura3DXPlus.apk

# Build Linux + Switch + Android together in one pass
python3 setup.py --mode build --platforms linux,switch,android --embed

# Fast lightweight dev APK without embedded data (push output/data/ via adb to /sdcard/Android/data/com.furahan.fura3dxplus/files/wmmt)
python3 setup.py --mode build --platforms android --no-embed

# Optional OpenGL ES fallback (ES 3, or ES 2 on older GPUs; if debugging a Vulkan driver quirk)
python3 setup.py --mode build --platforms android --embed --novk
```

### Installing on Xiaomi Pad 7 / Poco X5 Pro 5G (No `adb` Needed)
1. Copy `output/android/Fura3DXPlus.apk` to your tablet/phone (USB transfer, local file share, etc.).
2. Tap the APK to install (allow installing from your file manager if prompted).
3. On first launch, the app extracts the embedded game data into its private external storage (`Android/data/com.furahan.fura3dxplus/files/wmmt/`) with a live progress indicator (~15–30 seconds, first start only).
4. **Tip:** Hold `START + SELECT` for 1 second on a connected gamepad to toggle on-screen touch controls between `auto`, `on`, and `off`.

---

## 6. Headless Tabletop Verification Commands (Linux)

You can visually verify Tabletop layouts at Xiaomi Pad 7 (`3:2`) and Poco X5 Pro 5G (`20:9`) aspect ratios on Linux without a physical device:

```bash
# Xiaomi Pad 7 (3:2) — 2P Vertical Face-to-Face & 4P Tabletop
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_LOCAL_TEST=2:race MT3DX_LOCAL_TABLETOP=1 \
  MT3DX_SHOT=18 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=20 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1200x800 --hud touch

# Poco X5 Pro 5G (20:9) — 2P Vertical Face-to-Face + Touch Auto-Gas
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_LOCAL_TEST=2:race MT3DX_LOCAL_TABLETOP=1 MT3DX_LOCAL_AUTOGAS=1 \
  MT3DX_SHOT=18 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=20 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1200x540 --hud touch
```

---

## 7. 32-bit (`armeabi-v7a`) & Android TV

**Status:** **Implemented** (builds and packages are verified; on-device runs are not yet tested, see below).

### 32-bit APK (`--abi armv7`)
```bash
python3 build.py android --abi armv7            # output/android/Fura3DXPlus-armv7.apk (separate from the arm64 APK)
python3 build.py android --abi all              # both APKs in one go
python3 build.py android --abi armv7 --lite     # output/lite/android/Fura3DXPlusLite-armv7.apk
python3 build.py android --no-embed             # small APK + <name>-data.zip, imported in the app (docs/features/EDITIONS.md)
python3 build.py android --mini                 # output/android/Fura3DXPlus-Mini.apk (after tools/mini.py, docs/features/EDITIONS.md)
python3 setup.py --mode build --platforms android --abi armv7
```
- **Why it works:**
  - The recompiled physics keeps the arcade's 32-bit guest addresses as offsets into a heap buffer (`rc_mem`), so host pointer width never matters. This is what upstream Re3DX+'s 32-bit iOS build relied on.
  - The whole engine compiles cleanly for `armv7a-linux-androideabi28`.
- **Graphics:** the armv7 APK is always **OpenGL ES**. Most 32-bit and TV-box GPUs have no usable Vulkan.
- **Physics exactness:** `phys_rc.c` is built for armv7 with `-fno-vectorize -fno-slp-vectorize`. 32-bit NEON flushes float denormals to zero and scalar VFP does not, so only the scalar path matches the arcade bit for bit. arm64 SIMD is IEEE-exact and keeps its vectorizer.
- **Build details:**
  - Objects go to `build/android-armv7/` (Lite: `build/android-lite-armv7/`, which reuses the full build's `phys_rc.o`).
  - The library is `lib/armeabi-v7a/libwmmt.so`. API level 28 (Android 9+) is unchanged; AAudio needs 26+.
- **`vkgl.c` on 32-bit:** non-dispatchable Vulkan handles are `uint64_t` on 32-bit ABIs. The deferred-destroy list now stores them through `VK_HANDLE_TO_U64` / `VK_HANDLE_FROM_U64` instead of `uintptr_t`, which cut them in half.

### OpenGL ES 2 fallback (GLES builds)
- `egl_init()` (`platform/android/main_android.c`) tries an **ES 3** config and context first, then **ES 2** (`EGL_OPENGL_ES2_BIT`), each with 4x MSAA and then without. The log line `EGL config: OpenGL ES <n>, <s> samples` says which one it got.
- The game's own drawing is GLES2. Its ES 3 extras are looked up at run time and skipped when missing: `render_hq`'s blit and the half-float targets.
- **Vertex array objects:** `render_init()` (`src/render.c`) looks up `GL_OES_vertex_array_object` first, then the ES 3 core names. A GPU with neither stops with a clear log line (`render_init: this GPU has no vertex array objects`).
  - **Theoretical / Planned:** a no-VAO path, re-specifying attributes in `bind_batch()`, would cover the last ES 2-only drivers. That needs an ES 2-only device to verify.
- The manifest now asks for `glEsVersion 0x00020000`.

### Android TV (same APKs)
- **Launcher:** `LEANBACK_LAUNCHER` category, plus a 320×180 `android:banner` generated from the app icon and label (`tv_banner()` in `build_apk.py`).
- **Optional features:** `android.hardware.touchscreen`, `android.software.leanback` and `android.hardware.gamepad` are declared `required="false"`. Phones and TVs install the same APK.
- **Remote:** D-pad = directions, **OK / Enter = A** (decide), **Menu / Play-Pause = START**, **Back = BACK** (the existing `nativeBack`).
- **Touch controls:** a device without a touchscreen starts with `padActive`, so the touch controls stay hidden in `auto` mode.

### Verify
```bash
BT=$(ls -d ~/Android/Sdk/build-tools/* | sort -V | tail -1)
$BT/aapt2 dump badging output/android/Fura3DXPlus-armv7-noembed.apk | grep -E "leanback|banner|gl-es|not-required"
unzip -p output/android/Fura3DXPlus-armv7-noembed.apk lib/armeabi-v7a/libwmmt.so > /tmp/l.so && file /tmp/l.so   # ELF 32-bit ARM
```
- **Still to test on hardware:**
  - a 32-bit phone or TV box with GLES 3 or GLES 2;
  - an Android TV with remote-only navigation;
  - an arm64 phone, to confirm nothing changed there.

