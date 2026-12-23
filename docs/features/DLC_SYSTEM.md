# Cross-Platform DLC System (`.F3DLC`)

**Status:** Implemented & Verified (`v1.1.0`, format renamed to `.F3DLC` in `v1.2.1`) — Linux, Windows, macOS, Nintendo Switch (`deko3d`), and Android (`arm64-v8a`).

---

## 1. Overview & Directory Layout

Fura3DXPlus includes a built-in, toggleable, uninstallable DLC package loader (`src/dlc.h`, `src/dlc.c`) designed as the foundation for modular content packs (BGM packs today; custom cars, stories, routes, and party rulesets on the [Roadmap](../fura/ROADMAP.md)).

- **DLC Directory:** `<data_dir>/../dlc/`
  - **PC (Linux / Windows / macOS):** `output/dlc/`
  - **Nintendo Switch:** `sdmc:/switch/Fura3DXPlus/dlc/`
  - **Android:** `<app_files>/dlc/`
  - **Override:** `MT3DX_DLC_DIR` environment variable
- **Supported Formats:**
  1. **Unpacked pack folders:** `<dlc_root>/<pack_id>/manifest.json` (auto-detected on boot and on `RESCAN`).
  2. **Drop-in `.F3DLC` (ZIP) archives:** Auto-extracted via `zlib` (`extract_fura_zip()`) into `<dlc_root>/<pack_id>/` on scan (matched case-insensitively for `.F3DLC` / `.f3dlc`).

---

## 2. In-Game DLC Manager (`OPTIONS → DLC MANAGER` / `MENU_DLC`)

- **Filter tabs (`ALL` / `BGM` / `MAPS` / `COURSES`):** `LEFT` / `RIGHT`, or a tap.
- **Enable / Disable (`ON` / `OFF`):** `OK` toggles an installed pack without deleting it; state persists in `<save_dir>/dlc_state.cfg`.
- **Rescan (`RESCAN`):** Extracts any newly dropped `.F3DLC` archives and reloads the pack registry live.
- **Uninstall:** Press `VIEW` twice to confirm safe recursive removal of an installed pack.
- **PC Native File Picker (`IMPORT .F3DLC FILE`):**
  - Registered via platform capability flag `app_dlc_pick_row(1)` in [`platform/sdl2/main_sdl.c`](../../platform/sdl2/main_sdl.c).
  - Opens the OS file dialog (`zenity` / `kdialog` on Linux, `GetOpenFileNameA` on Windows, `osascript` on macOS) filtered to `*.F3DLC;*.f3dlc;*.zip`.
  - Cleanly omitted on console targets like Nintendo Switch.

---

## 3. `manifest.json` Format

Every pack contains a root `manifest.json`:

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

Currently implemented pack types:
- **`"type": "bgm"`** — Multi-track or single-track BGM packs integrated into **Meter & BGM → BGM sound source** (see [`CUSTOM_BGM.md`](CUSTOM_BGM.md)).

---

## 4. Reference Files

| File | Role |
|---|---|
| [`src/dlc.h`](../../src/dlc.h), [`src/dlc.c`](../../src/dlc.c) | `.F3DLC` ZIP extraction (`zlib`), `manifest.json` parser, pack registry, `dlc_state.cfg` persistence, safe uninstall |
| [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c) | `MENU_DLC` (`DLC MANAGER` screen), `dlc_pick_row` / `dlc_pick_req` capability hook |
| [`src/app.c`](../../src/app.c) | Boot-time DLC scan, import status reporting, capability plumbing |
| [`platform/sdl2/main_sdl.c`](../../platform/sdl2/main_sdl.c) | Desktop native `.F3DLC` file picker (`zenity` / `kdialog` / `GetOpenFileNameA` / `osascript`) |

DLC courses (`type: "course"`, Tier A routes and Tier B tracks): see [`CUSTOM_COURSES.md`](CUSTOM_COURSES.md).
