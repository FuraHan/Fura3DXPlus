# DLC packs (`.F3DLC`)

**Status:** works (`v1.1.0`; the format has been called `.F3DLC` since `v1.2.1`) on Linux, Windows, macOS, Nintendo Switch and Android (`arm64-v8a`). Full edition only.

## 1. Where packs live

The loader (`src/dlc.h`, `src/dlc.c`) reads map, course and [car](CUSTOM_CARS.md) packs. Players can switch a pack off or remove it in the game. Music, liveries and name plates are [mods](MODS.md). Story packs are on the [roadmap](../fura/ROADMAP.md).

| Platform | DLC folder (`<data_dir>/../dlc/`) |
|---|---|
| PC (Linux, Windows, macOS) | `output/dlc/` |
| Nintendo Switch | `sdmc:/switch/Fura3DXPlus/dlc/` |
| Android | `<app_files>/dlc/` |
| Anywhere else | set the `MT3DX_DLC_DIR` environment variable |

A pack comes in one of two forms:

1. **A folder:** `<dlc_root>/<pack_id>/manifest.json`. The game finds it when it starts and on `RELOAD`.
2. **A `.F3DLC` file (a ZIP):** drop it in the DLC folder. The next scan unpacks it into `<dlc_root>/<pack_id>/` with `zlib` (`install_zip()`). Upper and lower case both work (`.F3DLC`, `.f3dlc`). Every file is checked first. If one is damaged, nothing is installed, the installed version stays, and the archive is kept (`log.txt` says why).
   **Limit:** no file in an archive may be over 2 GB. Such a pack is refused as `TOO BIG`. On Windows and 32-bit Android the whole archive has to be under 2 GB too.

**While archives are unpacked** the game shows `INSTALLING DLC`: a row for each pack (`WAITING`, its percent, `DONE` or `FAILED`) and one bar for all of them. It comes at the start, on `RELOAD` and on `IMPORT`, and only if the work takes longer than 0.3 seconds. When all went well it closes by itself. If a pack failed, its name and the reason stay until you press OK or tap. A damaged archive is kept, so the page comes back at every start until you delete the file or put a good one in its place.

## 2. The DLC Manager (`EXTRAS > DLC MANAGER`, `MENU_DLC`)

On an old data folder that has no `EXTRAS` in the main menu, it is in `OPTIONS`.

- **Order:** `IMPORT .F3DLC FILES` (not on Switch) and `RELOAD` are the first rows of every tab, the packs follow.
- **Tabs** (`ALL`, `MAPS`, `COURSES`, `CARS`): `LEFT` / `RIGHT`, or a tap.
- **On and off:** `OK` switches a pack `ON` or `OFF` and leaves its files alone. The choice is kept in `<save_dir>/dlc_state.cfg`.
- **`RELOAD`:** unpacks new `.F3DLC` files and reads the packs again, without a restart.
- **Uninstall:** press `VIEW` twice. This deletes the pack's folder.
- **`IMPORT .F3DLC FILES`** (PC and Android): opens the system's file dialog, where you can choose many packs. They come in one after the other, with the page of §1, and then a line says how many came in and why one failed. On PC the dialog is `zenity` or `kdialog` on Linux, `GetOpenFileNameA` on Windows and `osascript` on macOS. There is no limit to the number of packs; of the cars, 1,000 can be on at once ([Modded cars](CUSTOM_CARS.md)). A frontend asks for this row with `app_dlc_pick_row(1)`, as [`platform/sdl2/main_sdl.c`](../../platform/sdl2/main_sdl.c) does; Switch does not, so the row is not there.

## 3. `manifest.json`

Every pack has one at its root:

```json
{
  "id": "my_world",
  "name": "My Custom World",
  "author": "YourName",
  "version": "1.0.0",
  "type": "map",
  "description": "An open world to drive in."
}
```

The guide of each type has its other fields.

| `type` | What it is | Guide |
|---|---|---|
| `"map"` | An open-world map | [`OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](OPEN_FREEROAM_AND_CUSTOM_MAPS.md) |
| `"course"` | A route on a stock city (Tier A) or a track of its own (Tier B) | [`CUSTOM_COURSES.md`](CUSTOM_COURSES.md) |
| `"car"` | A modded car, or a character who runs | [`CUSTOM_CARS.md`](CUSTOM_CARS.md) |
| `"bgm"` | Music, up to `v1.5.2`. It no longer plays. The manager still lists such a pack (`NOT USED`), so that you can uninstall it | Add its songs in [`EXTRAS > MODS > MUSIC`](MODS.md#music) |

## 4. Files

| File | What it does |
|---|---|
| [`src/dlc.h`](../../src/dlc.h), [`src/dlc.c`](../../src/dlc.c) | Unpacks ZIPs, reads `manifest.json`, lists the packs, saves `dlc_state.cfg`, uninstalls |
| [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c) | The `MENU_DLC` screen, and the file picker's hook (`dlc_pick_row`, `dlc_pick_req`) |
| [`src/app.c`](../../src/app.c) | Scans at the start (after the menus' pictures are loaded, so that the page can be drawn), reports how an import went, passes the platform's flags on. `app_busy_hook()` lets a frontend show a picture in the middle of long work; without it the page is not drawn and packs still install |
| [`platform/sdl2/main_sdl.c`](../../platform/sdl2/main_sdl.c) | The file dialog on PC |
| [`MainActivity.java`](../../platform/android/java/com/wmmt/port/MainActivity.java) | The file dialog on Android (`importDlc()`) |
