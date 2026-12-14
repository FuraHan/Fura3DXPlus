# Custom Camera Modes, DLC System & Custom BGM

**Status:** Implemented & Verified (`v1.1.0`) — Linux, Windows, macOS, Nintendo Switch (`deko3d`), and Android (`arm64-v8a`).

---

## 1. Custom Camera Modes & Global Camera Distance

### Camera Views (`src/car.h`, `src/car.c`, `src/app.c`)
Cycling **View Change** in-race (or selecting **Options → Gameplay → `DEFAULT CAMERA`**) steps through 8 camera modes (`CAM_CYCLE_VIEW[8]`):

| Cycle Index | Enum | Display Name | Behavior |
|---|---|---|---|
| `0` | `CAR_VIEW_BEHIND` | `ARCADE CHASE` | Original rigid arcade chase camera; respects global **Camera Distance** (`NEAR (ARCADE)` is bit-for-bit untouched). |
| `1` | `CAR_VIEW_CHASE` | `DYNAMIC CHASE` | Critically-damped spring chase camera trailing velocity heading (`CHASE CAM FEEL`: `TIGHT` / `BALANCED` / `LOOSE`). |
| `2` | `CAR_VIEW_ACTION` | `ACTION CAM` | Experimental Need for Speed–style chase cam: low rear stance, acceleration/speed pullback + FOV kick, lateral cornering swing, subtle Dutch-angle horizon roll (`±4.4°`), and >200 km/h micro-rumble. |
| `3` | `CAR_VIEW_NOHESI` | `MOUNTED CAM` | Experimental GoPro / Insta360 rear-boom mounted cam: bolted rigidly to the car's trunk/chassis (`up = car_up`) with ultra-wide 360-style FOV (`1.62–1.82 rad`) and high-speed boom vibration. |
| `4` | `CAR_VIEW_DRIFT` | `DRIFT CAM` | Experimental drift camera: locks strongly (92%) to travel velocity and aims ahead toward the corner exit so your car swings wide across the frame during drifts. |
| `5` | `CAR_VIEW_DRONE` | `DRONE CAM` | Experimental FPV chase drone: true 3D world-space spring flight behind the car with gentle cinematic cornering swoop and FPV horizon banking roll (`±8°`). |
| `6` | `CAR_VIEW_HOOD` | `HOOD CAM` | Renders own car hood/brow + full arcade rearview mirror (`GetInfoCarMirror`, `own = 0`). Automatically adapts height/forward offset via `sync_hood_bounds()` (`model->batches[i].hi[1..2]`) so sports cars sit at the windshield base and tall vans like **HIACE** sit cleanly above the front roof brow. |
| `7` | `CAR_VIEW_ROOF` | `BUMPER CAM` | Original arcade bumper/roof cam with rearview mirror and `BUMPER CAMERA FOV`. |

### Global Camera Distance (`CAMERA DISTANCE`)
- **Options → Gameplay → `CAMERA DISTANCE`** (`chasedist` in `option`) applies globally to **Arcade Chase**, **Dynamic Chase**, and **Action Cam**:
  - `0` — **`NEAR (ARCADE)`** (default; original arcade distance)
  - `1` — **`MEDIUM`**
  - `2` — **`FAR`**
  - `3` — **`HIGH`** (elevated camera for maximum traffic visibility)
- **In-race hotkey (PC):** Press **`V`** during a race (`app_cam_dist_cycle()` in `src/app.c`, `SDLK_v` without modifiers in `platform/sdl2/main_sdl.c`) to cycle distance live with an on-screen toast.
- **Stationary Cinematic Cam (PC / Switch / Android):** Auto-activates after 6 seconds of idling stopped (`< 2.5 km/h`, no throttle), or toggle manually when stationary with **`B`** on keyboard or **`SELECT` / `-`** on controllers (`car_cinematic_toggle()` / `app_cinematic_toggle()`). Cycles 4 HUD-free showcase angles (Low Hero Orbit, Front 3/4 Headlight Sweep, Rear 3/4 Wing/Exhaust Sweep, High Crane Orbit) and exits immediately when you accelerate or press View Change.
- **4P Split-Screen:** Per-sim spring state (`P.chase_*`, `P.action_*`, `P.hood_max_*`) and `CAM_CYCLE_VIEW[G.local_cam[p] % CAM_CYCLE_COUNT] != CAR_VIEW_ROOF` ensure all 4 viewports are independent and own-car meshes/shadows render in every view except Bumper Cam.

---

## 2. Cross-Platform DLC System (`src/dlc.h`, `src/dlc.c`, `MENU_DLC`)

- **DLC Directory:** `<data_dir>/../dlc/` (`output/dlc/` on PC, `sdmc:/switch/Fura3DXPlus/dlc/` on Switch) or `MT3DX_DLC_DIR`.
- **Supported Formats:**
  1. **Unpacked folders:** `<dlc_root>/<pack_id>/manifest.json` (auto-detected on boot & rescan).
  2. **Drop-in `.fura-dlc` (ZIP) archives:** auto-extracted via `zlib` (`extract_fura_zip()`) into `<dlc_root>/<pack_id>/` on scan.
- **DLC Manager (`OPTIONS → DLC MANAGER` / `MENU_DLC`):**
  - Toggle any pack **ON / OFF** (persists in `<save_dir>/dlc_state.cfg`).
  - Uninstall packs safely (`VIEW` twice to confirm).
  - **PC Native File Picker (`IMPORT .FURA-DLC FILE`):** enabled via capability flag `app_dlc_pick_row(1)` in `platform/sdl2/main_sdl.c` (`zenity` / `kdialog` on Linux, `GetOpenFileNameA` on Windows, `osascript` on macOS); cleanly omitted on Nintendo Switch.

---

## 3. Custom Music & Multi-Track DLC BGM Packs

### BGM Sound Sources (`Meter & BGM` → `BGM sound source` / `MENU_CARDSET`)
The **BGM sound source** row scrolls horizontally (`<` / `>`) across:
- `0..2`: Built-in arcade soundtracks (`WMMT 3/3DX/3DX+`, `MT 1&2`, `Wangan Midnight R`)
- `3`: **`CUSTOM MUSIC`** — automatically scans `<data_dir>/../bgm/` (`output/bgm/` on PC, `sdmc:/switch/Fura3DXPlus/bgm/` on Switch, or `MT3DX_BGM_DIR`)
- `4+`: **Each enabled `type: "bgm"` DLC pack**

Pressing **View Change** on the Time Zone / BGM screen (`MENU_BGM`) cycles **`RANDOM` → exact tracks (with live preview) → `NO BGM`**, identically to built-in arcade soundtracks, including in Free Drive (`menu_vs_song()`).

### Multi-Track Music Pack `manifest.json` Example
```json
{
  "id": "my_music_pack",
  "name": "My Wangan Mix",
  "author": "FuraHan",
  "version": "1.0.0",
  "type": "bgm",
  "description": "Custom multi-track BGM pack selectable in BGM Sound Source.",
  "logo": "logo.png",
  "tracks": [
    { "name": "Track One", "file": "track1.ogg" },
    { "name": "Track Two", "file": "track2.flac" }
  ]
}
```
*(Legacy single-track `"bgm_race": "race.ogg"` and auto-scanning all supported audio files in a pack folder also work automatically.)*

### Audio Format Support (`platform/sdl2/bgm.c`, `third_party/dr_libs/`)
| Platform | Native Built-in Decoders (Zero External Deps) | Extended Formats |
|---|---|---|
| **Nintendo Switch** | `.ogg` (`stb_vorbis`), `.flac` (`dr_flac`), `.mp3` (`dr_mp3`), `.wav` | — |
| **Android (`arm64-v8a`)** | `.ogg`, `.flac`, `.mp3`, `.wav` | — |
| **Linux / Windows / macOS** | `.ogg`, `.flac`, `.mp3`, `.wav` | `.m4a`, `.aac`, `.opus`, `.wma` (via `ffmpeg` pipe) |

### Persistence Across Reboots
- Each car's selected sound source persists in `garage` (`ccheck` + stable `cbgmid <key> <label>`, where `<key>` is `"custom"` or the DLC pack's `id`). If a DLC pack is later uninstalled or disabled, it safely falls back to `0` (`3/3DX/3DX+`).
- The last chosen track index persists as `lastbgm` in `option` (falling back to `RANDOM` if that track is no longer present).
