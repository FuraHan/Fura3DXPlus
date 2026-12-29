# Fura3DXPlus on Android

**Status:** works on Android with `arm64-v8a` and Vulkan. Tabletop split-screen works on Linux and Switch too. 32-bit and Android TV: §7.

How the APK is built, how players share one tablet or phone (tabletop split-screen), and how touch and gamepads reach the right player.

## 1. The platform

| Part | How | Notes |
|---|---|---|
| Target | `aarch64-linux-android28` (`arm64-v8a`), Android 9 or later | Built with the Android SDK's own tools (`aapt2`, `d8`, `zipalign -P 16`, `apksigner`) and the NDK's Clang. No Gradle |
| Graphics | Vulkan through [`platform/android/vkgl.c`](../../platform/android/vkgl.c), or OpenGL ES 3 with `--novk` | `vkgl.c` turns the GLES2 calls of `src/` into Vulkan. The shaders are compiled ahead from [`tools/vkprogs/`](../../tools/vkprogs/) |
| Sound | AAudio (`main_android.c`), music by [`platform/sdl2/bgm.c`](../../platform/sdl2/bgm.c) | The `.ogg` loops are exact to the sample; Android's `MediaPlayer` leaves a gap. `--embed` leaves out an `.m4a` that has an `.ogg` twin (about 150 MB) |
| Physics | `-ffp-contract=off -DRC_FPT=double` for `phys_rc.c` and `libwmmt.so` | The same results as on PC and Switch, which versus needs |
| Package | `com.furahan.fura3dxplus`, label `Fura3DXPlus`, key `.super3dx/android/debug.keystore` | The key stays the same, so a new APK installs over the old one and keeps the save |

### Two devices as examples

| Device | Screen | A player's view, 2P tabletop | A player's view, 4P tabletop | Suggested |
|---|---|---|---|---|
| Xiaomi Pad 7 (11.2", 3:2, 144 Hz) | `3200 × 2136` | `2136 × 1600`, the arcade's 4:3 | `1600 × 1068` (3:2) | 2P face to face or 4P, `TOUCH GAS: MANUAL` or `AUTO` |
| Poco X5 Pro 5G (6.67", 20:9, 120 Hz) | `2400 × 1080` | `1080 × 1200` (9:10) | `1200 × 540`, better with Bluetooth pads | 2P face to face with `TOUCH GAS: AUTO` |

## 2. Tabletop split-screen (`SCREEN LAYOUT: TABLETOP`)

Players sit across from each other with the device between them. The setting is `G.menu.local_tabletop` in `MENU_LOCAL_SETUP` (`SCREEN LAYOUT: STANDARD / TABLETOP`). Every platform has it; Android starts with `TABLETOP` (`app_tabletop_default(1)`).

| Players | `STANDARD` | `TABLETOP` |
|---|---|---|
| 2P | left `1P`, right `2P`, both `0°` | right half `1P` (`+90° CCW`), left half `2P` (`-90° CW`). Stand the device upright: `1P` is at the bottom, `2P` upside down at the top, and the horizons meet in the middle |
| 3P | top left `1P`, top right `2P`, bottom `3P`, all `0°` | bottom left `1P`, bottom right `2P` (`0°`), top `3P` (`180°`) |
| 4P | 2×2, all `0°` | bottom row `1P`, `2P` (`0°`), top row `3P`, `4P` (`180°`) |

### How the views are turned (`src/app.c`)

`vkgl.c` only has shaders compiled ahead, so turning uses one that is there already: `SIDES.prog` (`tools/vkprogs/f22b572c681136be.txt`) with `uDy = 0.0f` and `aShade = 1.0f`.

1. `split_viewport_ex(n, p, tabletop, fb_w, fb_h, &vx, &vy, &vw, &vh, &rot_deg)` gives a seat's place on the screen and its angle (`0`, `180`, `+90`, `-90`).
2. An upright seat (`rot_deg == 0`) is drawn straight to the screen (framebuffer `0`), at no extra cost.
3. A turned seat is drawn off screen first. Each has its own RGBA8 texture and `GL_DEPTH24_STENCIL8` (`0x88F0`) renderbuffer in `LOCAL_VP[4]`, because Vulkan must not read and write one texture in the same command buffer. The size is `(rw, rh) = (vh, vw)` for `±90°` and `(vw, vh)` for `180°`.
4. `local_vp_blit` copies it to the screen turned, not mirrored (`det = +1`). `vkgl.c` keeps OpenGL's row order in off-screen textures (its lines 3 to 7 say how), so one table does for Vulkan, GLES3, Switch and PC. It is used in all 4 parts: car select, course vote, tuning and race.
5. In a race one `||` pause button sits where the views meet, in place of each seat's own, so everybody can reach it.

## 3. Touch controls for each seat

The seats use the game's own touch buttons from [`src/hud.c`](../../src/hud.c) (`HUD_STYLE_TOUCH`), made to fit.

- **Own state ([`src/hud.h`](../../src/hud.h), [`src/hud.c`](../../src/hud.c)):** `SHIFT_ID[2]` and `SHIFT_FLASH[2]` moved into `hud_state` (`shift_id[2]`, `shift_flash[2]`), with `hide_touch_keys`, `hide_pause_key`, `auto_gas` and `local_split` beside them. A CPU's view sets `hide_touch_keys = 1` and shows only the dials.
- **Size (`local_key_k`, `hud_wide_layout`):**
  - `local_key_k(rw, rh, n_players)` gives the buttons' scale: about `1.05` for 2P on the Pad 7 (4:3), `1.15` for 4P there (3:2), `0.84` for 2P on the Poco (9:10). Steering on the left and pedals on the right then never overlap, not even on half a 20:9 phone.
  - `hud_wide_layout()` scales `HUD_K`, `SHIFT_K`, `CLUSTER_X`, `SHIFT_X` and the top buttons with it when `edge < 0`.
- **`TOUCH GAS: MANUAL / AUTO` (`m->local_auto_gas`):** `AUTO` holds full gas (`in->throttle = 1.0f`) unless you brake, and lights the gas button. Two fingers are then enough on a phone.
- **Fingers (`app_touch` in [`src/app.c`](../../src/app.c)):** up to 16 at once (`LOCAL_PTR[16]`). At `TOUCH_BEGAN` a finger belongs to the view under it, or presses the middle `||` button. Its place is turned back by `-rot_deg` into that seat's `1024 × 768` space and goes to `menu_touch(&G.local_menu[seat], ...)` or `hud_touch(&G.local_hud[seat], ...)`, with the same `hud_wide(v_edge, local_key_k(...))` as the drawing.

## 4. Gamepads, keyboard and versus

- **Up to 4 gamepads, Bluetooth or USB ([`MainActivity.java`](../../platform/android/java/com/wmmt/port/MainActivity.java), [`main_android.c`](../../platform/android/main_android.c)):** each `InputDevice` gets a slot `0..3` (`padSlot`). Its name goes through `nativePadInfo` to `app_set_pad_info()`, its buttons and sticks to `app_input_p` and `app_axis_p`. Each pad vibrates on its own with Android 12's `VibratorManager` (`rumbleP`); otherwise slot `0` uses the device's own vibration.
- **What counts as a gamepad:** some phones report a built-in part (fingerprint reader, sensors) as a gamepad. It took seat 1P and its noise hid the touch keys.
  - At the start only a device with `A` and `B`, a stick and a vendor number gets a slot (`realPad()`). Anything else gets one when a button on it is pressed. Its sticks alone do nothing.
  - Only a button, or a stick pushed more than half way, counts as "a pad is in use".
  - `log.txt` has a line `pads: ...` for each device: its name, sources, vendor and slot. Send it if a phone still loses touch.
- **Touch and pads in split screen:** a pad in use hides the touch keys of its own view only. A touch in that view brings them back. In the menus touch works in every view at all times.
- **Platform flags (`start_game()`):** `app_pad_only(1)`, `app_tabletop_default(1)`, `app_vs_kbd_row(1)`.
- **Typing an address (`showVsKeyboard`):** in `ONLINE VERSUS`, press `VIEW` or tap the address row. An Android box (`AlertDialog`, `EditText`) takes an IP address, `hostname:port` or a room code (`nativeVsSetAddr`, `app_vs_set_addr()`).
- **Versus:** Android has the same protocol (`VS_BUILD 182`) and the same physics (`-ffp-contract=off`) as PC and Switch, so they can race each other ([`CROSSPLATFORM_NET.md`](../features/CROSSPLATFORM_NET.md)).

## 5. Build and install

### What you need

- The Android SDK with `build-tools >= 35`, a platform (`platforms/android-34+`) and an NDK (`ndk/`). It is looked for in `$ANDROID_HOME`, `$ANDROID_SDK_ROOT` and `~/Android/Sdk`.
- JDK 17 or later (`javac`, `keytool`), from `$JAVA_HOME` or the `PATH`.
- The converted data in `output/data/` and the generated C sources (`python3 setup.py --mode data <arcade_dump>`).

### Build

```bash
# APK with output/data/ inside: install it on the phone or tablet, no adb needed
python3 setup.py --mode build --platforms android --embed
# Output: output/android/Fura3DXPlus.apk

# Linux, Switch and Android in one go
python3 setup.py --mode build --platforms linux,switch,android --embed

# Small APK without the data (push output/data/ with adb to /sdcard/Android/data/com.furahan.fura3dxplus/files/wmmt)
python3 setup.py --mode build --platforms android --no-embed

# OpenGL ES instead of Vulkan (ES 3, or ES 2 on older GPUs)
python3 setup.py --mode build --platforms android --embed --novk
```

### Install without `adb`

1. Copy `output/android/Fura3DXPlus.apk` to the tablet or phone.
2. Tap it. Android may ask you to allow installing from your file manager.
3. The first start unpacks the game data to `Android/data/com.furahan.fura3dxplus/files/wmmt/`, about 15 to 30 seconds, and shows how far it is.
4. Hold `START + SELECT` on a gamepad for 1 second to switch the touch controls between `auto`, `on` and `off`.

## 6. Checking the tabletop views on Linux

This draws them in the shape of the Pad 7 (`3:2`) and the Poco X5 Pro 5G (`20:9`), without a device:

```bash
# Xiaomi Pad 7 (3:2), 2P face to face (MT3DX_LOCAL_TEST=4:race for 4P)
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_LOCAL_TEST=2:race MT3DX_LOCAL_TABLETOP=1 \
  MT3DX_SHOT=18 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=20 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1200x800 --hud touch

# Poco X5 Pro 5G (20:9), 2P face to face, TOUCH GAS: AUTO
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_LOCAL_TEST=2:race MT3DX_LOCAL_TABLETOP=1 MT3DX_LOCAL_AUTOGAS=1 \
  MT3DX_SHOT=18 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=20 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1200x540 --hud touch
```

## 7. 32-bit devices (`armeabi-v7a`) and Android TV

**Status:** builds and packages are checked; not yet run on a device (see the end of this section).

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
- **Graphics:** the armv7 APK always uses OpenGL ES. Most 32-bit and TV-box GPUs have no usable Vulkan.
- **Physics exactness:** `phys_rc.c` is built for armv7 with `-fno-vectorize -fno-slp-vectorize`. 32-bit NEON flushes float denormals to zero and scalar VFP does not, so only the scalar path matches the arcade bit for bit. arm64 SIMD is IEEE-exact and keeps its vectorizer.
- **Build details:**
  - Objects go to `build/android-armv7/` (Lite: `build/android-lite-armv7/`, which reuses the full build's `phys_rc.o`).
  - The library is `lib/armeabi-v7a/libwmmt.so`. API level 28 (Android 9+) is unchanged; AAudio needs 26+.
- **`vkgl.c` on 32-bit:** non-dispatchable Vulkan handles are `uint64_t` on 32-bit ABIs. The deferred-destroy list now stores them through `VK_HANDLE_TO_U64` / `VK_HANDLE_FROM_U64` instead of `uintptr_t`, which cut them in half.

### OpenGL ES 2 fallback (GLES builds)
- `egl_init()` (`platform/android/main_android.c`) tries an ES 3 config and context first, then ES 2 (`EGL_OPENGL_ES2_BIT`), each with 4x MSAA and then without. The log line `EGL config: OpenGL ES <n>, <s> samples` says which one it got.
- The game's own drawing is GLES2. Its ES 3 extras are looked up at run time and skipped when missing: `render_hq`'s blit and the half-float targets.
- **Vertex array objects:** `render_init()` (`src/render.c`) looks up `GL_OES_vertex_array_object` first, then the ES 3 core names. A GPU with neither stops with a clear log line (`render_init: this GPU has no vertex array objects`).
  - Planned: a path without them, which sets the attributes again in `bind_batch()`. It would cover the last ES 2-only drivers. That needs an ES 2-only device to verify.
- The manifest now asks for `glEsVersion 0x00020000`.

### Android TV (same APKs)
- **Launcher:** `LEANBACK_LAUNCHER` category, plus a 320×180 `android:banner` generated from the app icon and label (`tv_banner()` in `build_apk.py`).
- **Optional features:** `android.hardware.touchscreen`, `android.software.leanback` and `android.hardware.gamepad` are declared `required="false"`. Phones and TVs install the same APK.
- **Remote:** the D-pad moves, OK / Enter is `A`, Menu / Play-Pause is `START`, Back is `BACK` (`nativeBack`, as before).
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
