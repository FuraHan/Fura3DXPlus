# Your own music

**Status:** works (`v1.1.0`) on Linux, Windows, macOS, Nintendo Switch and Android (`arm64-v8a`). Full edition only.

## 1. Choosing it (`Meter & BGM` > `BGM sound source`, `MENU_CARDSET`)

The **BGM sound source** row scrolls with `<` and `>`:

| Position | Music |
|---|---|
| `0..2` | The arcade's soundtracks: `WMMT 3/3DX/3DX+`, `MT 1&2`, `Wangan Midnight R` |
| `3` | `CUSTOM MUSIC`: every file in `<data_dir>/../bgm/` (`output/bgm/` on PC, `sdmc:/switch/Fura3DXPlus/bgm/` on Switch, or the folder in `MT3DX_BGM_DIR`) |
| `4+` | One entry for each `"type": "bgm"` pack that is on ([DLC Manager](DLC_SYSTEM.md)) |

On the Time Zone / BGM screen (`MENU_BGM`), **View Change** goes through `RANDOM`, each track (it plays as you choose it) and `NO BGM`, the same as with the arcade's soundtracks. This works in Time Attack, Story and Free Drive (`menu_vs_song()`).

## 2. A music pack

In a `.F3DLC` file or a `dlc/<pack_id>/` folder:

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

Two shorter forms work too: the older `"bgm_race": "race.ogg"` for a single track, and no track list at all, in which case the game takes every audio file it can play in the pack's folder.

## 3. Formats (`platform/sdl2/bgm.c`, `third_party/dr_libs/`)

| Platform | Built in | With `ffmpeg` |
|---|---|---|
| Nintendo Switch, Android (`arm64-v8a`) | `.ogg` (`stb_vorbis`), `.flac` (`dr_flac`), `.mp3` (`dr_mp3`), `.wav` | none |
| Linux, Windows, macOS | the same | `.m4a`, `.aac`, `.opus`, `.wma`, through a pipe |

## 4. What is remembered

- **The source, for each car:** in `garage`, as `ccheck` and `cbgmid <key> <label>`. The key is `"custom"` or the pack's `id`. If the pack is switched off or removed, the car goes back to source `0` (`3/3DX/3DX+`).
- **The last track:** `lastbgm` in `option`. If the track is gone, it is `RANDOM`.
