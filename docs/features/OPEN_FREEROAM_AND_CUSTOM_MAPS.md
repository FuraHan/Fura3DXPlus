# Open Free Roam & Custom `.F3DLC` Open-World Maps (`v1.3.0`)

**Status:** **Implemented & Verified** (`v1.3.0`, cross-platform C engine + Python map packing & Blender export tools)

---

## Overview

`v1.3.0` adds two tightly integrated open-world driving systems to **Fura3DXPlus**:

1. **Stock City Open Free Roam (Unchained):** Accessed directly from the Free Drive area selector (`OPEN ROAM` / `DLC MAPS`), strips arcade route-pick gates and wrong-way reversal walls, allows instant starts without the rolling countdown, and adds gradual `0 → 15 km/h` reversing when holding Brake at a standstill.
2. **Custom `.F3DLC` Open-World Maps (`WPK2` + `WCL2`):** Load arbitrary 3D worlds (arenas, islands, mountain roads, or full multi-kilometer open worlds) packaged as `.F3DLC` ZIP archives or unpacked folders under `dlc/`, driven by **100% authentic `phys_rc.c` (`CMachine`) arcade physics** rather than a separate toy physics engine.

---

## Architecture

### 1. Authentic `CMachine` Physics on Arbitrary Open Worlds (`src/car.c`, `src/collide.c`)

The recompiled arcade physics (`phys_rc.c`) assumes a spline-based highway (`CCourse`). Instead of replacing `CMachine` with synthetic physics, custom maps run the real arcade car simulation on an **infinite flat virtual straightaway** (`car_cmap_*`) and project its true rigid-body velocity onto the custom world's `WCL2` triangle mesh:

- **Direct Momentum Velocity Extraction (`src/car.c`):** Reads `CMachine`'s true forward and lateral velocity directly from rigid-body linear momentum (`MF(P.m + 0xab0u..0xab8u) * (inv_m * 0.001f)`) projected onto the car basis (`orig_B[8..10]` forward, `orig_B[0..2]` right), with hard physical clamps (`[-10, 120] m/s` forward, `[-50, 50] m/s` lateral). Reading momentum directly eliminates position-differentiation velocity spikes during virtual straightaway recenters.
- **Drift-Free Infinite Arena Recenter:** Automatically recenters `CMachine` back onto the virtual straightaway whenever lateral offset `|sx| > 2000 mm`, heading error `> 0.28 rad`, or odometer `> 25000 mm`, holding a 1-frame yaw-delta guard (`P.cmap_recentered`) so heading never glitches.
- **4-Substep `WCL2` Ground & Wall Integration:**
  - Unconditional ground penetration clamping (`P.cmap_pos[1] <= gy`) with ramp-lip launch detection (`P.cmap_ramp_vy`) and 4-wheel footprint fallback rays (`±7 du`) to bridge hairline tile seams.
  - Curb-clearing capsule wall probes (`y0 = y + 5.5 du`, `y1 = y + 16 du`) that slide smoothly along walls without snagging curbs or lifting the car.
  - Gradual standstill reverse (`0 → 15 km/h` backwards while holding Brake).
  - Smoothed visual height, pitch/roll alignment to ground normal, and zeroed phantom `camfx` shake (`c->camfx[0..3]`).

### 2. `WCL2` Collision Mesh Format (`src/collide.h`, `src/collide.c`)

`WCL2` is a memory-mapped (`mmap` on POSIX/Linux/Android, heap fallback on Windows/Switch via `nxport.h`) 2D spatial-hash grid of world triangles split into **ground** (`|ny| >= 0.42`) and **wall** buckets:

- **Fast Queries:** `col_ground_ex()` (downward raycast with `y_top` ceiling ignore so overpasses/bridges work cleanly) and `col_wall_push()` (horizontal circle-vs-triangle pushout).
- **Surface Material Flags:** Supports asphalt, dirt, grass, gravel, curb, concrete, and water (`COL_SURF_*`).
- **Auto-Collision Generation:** `tools/pack_custom_map.py` automatically classifies visual/collision triangles by normal (`ny >= 0.42` → ground, vertical → walls) and builds the `WCL2` spatial grid with zero manual hitbox tagging required.

### 3. `WPK2` World Mesh & Renderer (`src/app.c`, `src/render.c`)

- Reuses the native `WPK2` indexed batch renderer (`wpk_open`, `wpk_upload`, `wpk_draw`) with `G.fr_track.two_sided = 1` for custom maps so back-facing geometry never disappears.
- Supports up to 65,534 textures, `uint16` indexed vertex batches (`<= 60,000` vertices per batch), and draw-distance groups (`WPK_LONG` 1000 m, `WPK_SHORT` 700 m, `WPK_GROUND` 500 m).
- Optional custom `minimap.png` rendered with `minimap_bounds: [min_x, min_z, max_x, max_z]` (automatically omitted when absent).

### 4. Arcade `DLC MAPS` Card Carousel & `DLC MANAGER` (`src/menu.c`, `src/dlc.c`)

- **`MENU_FREEROAM` (`DLC MAPS`):** Arcade-style horizontal card carousel (matching `MENU_VS_AREA`) showing every enabled `.F3DLC` map pack sorted alphabetically, with custom thumbnail support (black `"DLC"` fallback), spawn point selector (`SPAWN: ...`), `TIME: DAY / NIGHT` toggle, and `STOCK MAPS` switch.
- **Filterable `DLC MANAGER` (`MENU_DLC`):** Clickable/controller filter tabs (`ALL`, `BGM`, `MAPS`, `COURSES`), toggle ON/OFF, uninstall, live reload, and desktop `.F3DLC` file picker.

---

## `.F3DLC` Map Pack Layout

A `.F3DLC` map pack is a standard ZIP archive (or unpacked directory inside `dlc/<pack_id>/`) containing:

```text
my_custom_map/
├── manifest.json       # Pack metadata, spawn points, minimap bounds
├── map.wpk             # WPK2 visual world (day; optional map_night.wpk)
├── map.wcl             # WCL2 spatial-hash collision mesh
├── minimap.png         # Optional top-down radar map
└── thumb.png           # Optional card thumbnail (fallback: "DLC")
```

### Example `manifest.json`

```json
{
  "id": "fura_sandbox",
  "name": "Fura Open Sandbox",
  "author": "FuraHan",
  "version": "1.0.0",
  "type": "map",
  "description": "Open-world test arena: highway straight, multi-level overpass, jump ramps.",
  "capabilities": ["freeroam"],
  "wpk_day": "map.wpk",
  "wcl": "map.wcl",
  "minimap": "minimap.png",
  "minimap_bounds": [-600.0, -600.0, 600.0, 600.0],
  "kill_y": -10.0,
  "spawns": [
    { "name": "Highway Straight", "pos": [0.0, 0.5, 0.0], "yaw_deg": 0.0 },
    { "name": "Overpass Deck",    "pos": [120.0, 12.0, -80.0], "yaw_deg": 90.0 }
  ]
}
```

---

## Authoring Tools (`tools/`)

| Tool | Purpose |
|---|---|
| [`tools/pack_custom_map.py`](../../tools/pack_custom_map.py) | Converts `.obj` / `.glb` / `.gltf` 3D scenes into `.F3DLC` map packs (`map.wpk` + `map.wcl` + `manifest.json` + auto-generated `minimap.png`) with automatic ground/wall collision classification, or generates the bundled `fura_sandbox` demo arena (`--sandbox`). |
| [`tools/blender_export_f3map.py`](../../tools/blender_export_f3map.py) | Blender add-on script for exporting scenes and `SPAWN_*` empties directly to `.F3DLC`-ready assets. |

### Quick Example: Build the Built-In Sandbox Pack

```bash
python3 tools/pack_custom_map.py --sandbox --out output/dlc_packs/fura_sandbox.F3DLC
```

### Quick Example: Convert Your Own `.obj` or `.glb` Map

```bash
python3 tools/pack_custom_map.py my_world.glb \
  --id my_world \
  --name "My Custom World" \
  --author "YourName" \
  --out output/dlc_packs/my_world.F3DLC
```

Then import `my_world.F3DLC` via **OPTIONS → DLC MANAGER → IMPORT .F3DLC FILE** (or drop it directly into `dlc/`).

---

## Key Files & Symbols (Fork Porting Reference)

| File | Key Additions |
|---|---|
| [`src/collide.h`](../../src/collide.h), [`src/collide.c`](../../src/collide.c) | `WCL2` loader (`col_load`, `col_free`), `col_ground_ex`, `col_wall_push`, `COL_SURF_*` |
| [`src/car.h`](../../src/car.h), [`src/car.c`](../../src/car.c) | `car_set_custom_map`, `car_cmap_active`, momentum-based `CMachine` projection, 4-substep `WCL2` integration, gradual standstill reverse (`0 → 15 km/h`), unchained stock Free Roam |
| [`src/dlc.h`](../../src/dlc.h), [`src/dlc.c`](../../src/dlc.c) | `DLC_TYPE_MAPS`, `DLC_TYPE_ROUTES`, `dlc_freeroam_map_count/get`, spawn & `minimap_bounds` parser |
| [`src/app.c`](../../src/app.c) | Custom map lifecycle (`G.fr_track`, `G.fr_col`, `G.fr_track.two_sided = 1`), custom minimap rendering, kill-plane respawn |
| [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c) | `MENU_FREEROAM` (`DLC MAPS` arcade card carousel), `MENU_DLC` clickable filter tabs, `DLC MAPS` button on `MENU_VS_AREA` |
| [`src/hud.c`](../../src/hud.c) | Optional custom map minimap radar & clean HUD omission when no minimap is provided |

---

## Verification

```bash
# Build Linux binary
python3 build.py exe --target linux && python3 build.py package --target linux

# Headless DLC MAPS menu screenshot
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=60 \
  MT3DX_SHOT=18 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=20 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1280x720
```
