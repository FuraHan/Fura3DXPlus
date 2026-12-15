# Custom Music & Multi-Track DLC BGM

**Status:** Implemented & Verified (`v1.1.0`) — Linux, Windows, macOS, Nintendo Switch (`deko3d`), and Android (`arm64-v8a`).

---

## 1. BGM Sound Sources (`Meter & BGM` → `BGM sound source` / `MENU_CARDSET`)

The **BGM sound source** row scrolls horizontally (`<` / `>`) across:

- **`0..2`:** Built-in arcade soundtracks (`WMMT 3/3DX/3DX+`, `MT 1&2`, `Wangan Midnight R`)
- **`3`:** **`CUSTOM MUSIC`** — automatically scans `<data_dir>/../bgm/` (`output/bgm/` on PC, `sdmc:/switch/Fura3DXPlus/bgm/` on Switch, or `MT3DX_BGM_DIR`)
- **`4+`:** **Each enabled `"type": "bgm"` DLC pack** (installed via [`.F3DLC` DLC Manager](DLC_SYSTEM.md))

Pressing **View Change** on the Time Zone / BGM screen (`MENU_BGM`) cycles **`RANDOM` → exact tracks (with live preview) → `NO BGM`**, identically to built-in arcade soundtracks, across Time Attack, Story Mode, and Free Drive (`menu_vs_song()`).

---

## 2. Multi-Track DLC Music Pack Schema

Inside a `.F3DLC` archive or unpacked `dlc/<pack_id>/` folder:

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

---

## 3. Audio Format Support (`platform/sdl2/bgm.c`, `third_party/dr_libs/`)

| Platform | Native Built-in Decoders (Zero External Deps) | Extended Formats |
|---|---|---|
| **Nintendo Switch** | `.ogg` (`stb_vorbis`), `.flac` (`dr_flac`), `.mp3` (`dr_mp3`), `.wav` | — |
| **Android (`arm64-v8a`)** | `.ogg`, `.flac`, `.mp3`, `.wav` | — |
| **Linux / Windows / macOS** | `.ogg`, `.flac`, `.mp3`, `.wav` | `.m4a`, `.aac`, `.opus`, `.wma` (via `ffmpeg` pipe) |

---

## 4. Persistence Across Reboots

- Each car's selected sound source persists in `garage` (`ccheck` + stable `cbgmid <key> <label>`, where `<key>` is `"custom"` or the DLC pack's `id`). If a DLC pack is later disabled or uninstalled, it safely falls back to `0` (`3/3DX/3DX+`).
- The last chosen track index persists as `lastbgm` in `option` (falling back to `RANDOM` if that track is no longer present).
