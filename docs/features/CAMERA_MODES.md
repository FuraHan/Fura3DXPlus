# Custom Camera Modes & Stationary Cinematic Cam

**Status:** Implemented & Verified (`v1.1.0`–`v1.1.1`) — Linux, Windows, macOS, Nintendo Switch (`deko3d`), and Android (`arm64-v8a`).

---

## 1. Camera Views (`src/car.h`, `src/car.c`, `src/app.c`)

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

---

## 2. Global Camera Distance (`CAMERA DISTANCE`)

- **Options → Gameplay → `CAMERA DISTANCE`** (`chasedist` in `option`) applies globally to **Arcade Chase**, **Dynamic Chase**, and **Action Cam**:
  - `0` — **`NEAR (ARCADE)`** (default; original arcade distance)
  - `1` — **`MEDIUM`**
  - `2` — **`FAR`**
  - `3` — **`HIGH`** (elevated camera for maximum traffic visibility)
- **In-race hotkey (PC):** Press **`V`** during a race (`app_cam_dist_cycle()` in [`src/app.c`](../../src/app.c), `SDLK_v` without modifiers in [`platform/sdl2/main_sdl.c`](../../platform/sdl2/main_sdl.c)) to cycle distance live with an on-screen toast.

---

## 3. Stationary Cinematic Cam (PC / Switch / Android)

- **Auto-activation:** Activates automatically after **6 seconds** of idling stopped (`< 2.5 km/h`, no throttle).
- **Manual toggle when stationary:** Press **`B`** on keyboard or **`SELECT` / `-`** on controllers (`car_cinematic_toggle()` / `app_cinematic_toggle()`).
- **Angles:** Cycles 4 HUD-free showcase angles — Low Hero Orbit, Front 3/4 Headlight Sweep, Rear 3/4 Wing/Exhaust Sweep, and High Crane Orbit — and exits immediately when you accelerate or press View Change.

---

## 4. 4P Split-Screen & Experimental Lab Compatibility

- **4P Split-Screen:** Per-sim spring state (`P.chase_*`, `P.action_*`, `P.hood_max_*`) and `CAM_CYCLE_VIEW[G.local_cam[p] % CAM_CYCLE_COUNT] != CAR_VIEW_ROOF` ensure all 4 viewports are independent and own-car meshes/shadows render in every view except Bumper Cam.
- **Experimental Lab:** Integrates with `lab_scale_cam()` (projective-similarity eye scaling vs. `FIXED (NORMAL)` RC/Giant camera mode) — see [`EXPERIMENTAL_LAB.md`](EXPERIMENTAL_LAB.md).
