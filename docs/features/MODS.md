# Mods: liveries, name plates and music (`.f3mod`)

**Status:** works since `v1.6.0`. Run on Linux. An earlier build of the same framework ran on an Android phone. Nothing of it has run on a Nintendo Switch yet, and macOS was not built. Full and Mini only: Lite and Micro have no `MODS`, but the plain picture in `mods/nameplate` still works there.

`EXTRAS > MODS` holds what players make themselves, in three tabs: **LIVERIES**, **NAME PLATES** and **MUSIC**. Each has its editor in the game. What you
make can be exported as a `.f3mod` file, and others import that file. Mods only change what you see and hear: the driving, the times and the rankings are the same
with and without them. Maps and courses are [`.F3DLC` packs](DLC_SYSTEM.md), which are something else.

**Only you see your livery and plate.** Nothing of a mod is sent in LAN or online versus, so nobody has to download anything. The others see your car with
its own paint and sticker. **Music packs play in every race on your own device**, NPC Versus and Local Multi included, but never in LAN or online versus: there
everybody has the arcade's music, and the player whose turn it is picks from the arcade's list. Your car keeps its pack for the next race.

**Super3DX+ files work here.** `IMPORT` takes its `.s3mod` files as well. The two are the same inside, so a `.f3mod` works in a Super3DX+ that has the mods once you rename it to `.s3mod`.

## Getting files in and out

- **IMPORT**, at the top right of every tab, opens the system's file dialog (on Android its file picker, on the Switch [a list](#nintendo-switch)). It takes `.f3mod` and `.s3mod` files of every kind. The game sees what the
  file is, adds it, and opens its tab with it chosen.
- Your own pictures and songs go in where you make something:

  | What you have | Where it goes in |
  |---|---|
  | A picture to stick on the car | the livery editor > `ADD A PICTURE` |
  | A painted template | `NEW LIVERY` > `2. ADD MY PICTURE` |
  | A picture for a name plate | `NEW NAME PLATE` > `2. ADD MY PICTURE` |
  | Songs and a cover | the pack's `EDIT` > `ADD SONGS`, `CHOOSE THE COVER` |

- On a PC you can also drop a file on the game's window while `MODS` is open.
- Or put a `.f3mod` in the `mods` folder: it is taken in the next time you open `MODS`, and the file then goes to `mods/imported`.
- **EXPORT** and **SAVE THE TEMPLATE** write to `mods/exports`. On Android a copy goes to `Downloads/Fura3DXPlus` as well.

The `mods` folder is beside the `data` folder: `output/mods/` on a PC, `sdmc:/switch/Fura3DXPlus/mods/` on the Switch, the app's files folder on Android. On a PC a `mods` folder beside
the program comes first. Updates of the game leave it alone. A file that is damaged is
refused with the reason, and nothing of it stays behind. Nothing you import writes over something you already have.

Pictures are PNG or JPG, from 8 to 4096 pixels a side. PNG keeps see-through places.

**Linux:** the file dialog needs `zenity` or `kdialog`. Without them, drop the file on the window or put it in the `mods` folder.

## Liveries

Each car has 64 places. **CHANGE CAR** picks the car: one of your garage's, or any other to make a livery for it. **USE ON MY CAR** puts the livery on the garage car and
**TAKE IT OFF** removes it. The livery lies over the paint and over the arcade's sticker. Where it is see-through, the paint shows, so one livery works on every colour.

### The editor

`NEW LIVERY` is the last row of the list; **OPEN THE EDITOR** starts an empty one. **EDIT** opens one you have.

| Button | What it does |
|---|---|
| `LEFT` `RIGHT` `TOP` `FRONT` `REAR` | the side you look from; a new picture goes on that side |
| `UV` | the car's paint page as the arcade lays it out, every panel beside the others. It has the pictures of all sides. Drag a picture onto any panel and it goes there. Press again to go closer, and at the end back to the whole page |
| `LOOK ROUND` | turn the car round by hand |
| `ADD A PICTURE` | another picture, 300 at most. The list has the topmost first; its two arrows change the order |
| `MOVE` `SIZE` `TURN` `FADE` | the tool. The four buttons over it do a small step, on while they are held. `FADE` is how much of the paint shows through |
| `FLIP` `OTHER SIDE` `COPY` `REMOVE` | mirror the picture, put it on the other side of the car, a second one of it, take it away |
| `BODY COLOUR` | one colour for the whole body. Lamps, glass and trim stay as they are |

**The chosen picture can be changed on the car itself.** Drag it to move it. Drag one of its four squares to make it larger or smaller, and the round knob to turn it; the knob catches
lightly where the picture is straight. On a touch screen, two fingers move, size and turn it at once. With a mouse, the wheel changes its size. One drag is one step for `UNDO`.

A livery with many large pictures opens over a few seconds, and the editor then shows them a little less sharp to save memory. Your files are not changed.

In `UV`, the wheel or two fingers on an empty place go closer, and dragging an empty place moves the view.

With a pad or the keyboard, press a tool: the arrows or the left stick then work it, `Q` and `E` or the right stick change size and turn, OK ends. Your changes are kept when you leave.

A picture lies flat over the car as you see it from that side, so it runs over doors and fenders without a break. `UV` shows every panel
once. How the panels lie differs from car to car: on most the right side is upside down, on some both sides stand upright. A picture turns with its panel there, so it is the right way up on the car.
Black trim, such as window frames, stays black. A mirror can show a picture on both sides of the car, because the arcade uses one piece of paint for both.

**Typing names:** on Android the phone's own keyboard comes up when you touch a name. If you opened it with a pad, the game's own keys come up. Touch the text field to
change to the phone's keyboard. On a PC, type as in any other program, or paste with Ctrl+V.
The left and right arrow keys, `Home` and `End` move the cursor. With a pad, `LB` and `RB` (`L1` and `R1`) move it. The game's own keys have two arrows for it.

**Names can be in any language**, Japanese, Chinese, Russian or Arabic for example. The device's own text system draws them, so they look a little different on each device. On Linux this needs
Pango, which nearly every desktop has. On macOS, on the Switch, and without Pango, such a letter shows as `?`, but the name is kept. The game's own on-screen keys have only English letters. A name has at most 32
letters, a maker 24, a song title 55.

### With your own paint program

1. `NEW LIVERY` > **1. SAVE THE TEMPLATE** writes two pictures of the car's paint page, 2048 x 2048: `<car>_template.png` with its lines and the names of the sides, and `<car>_paint.png`, the page in white, which shows where lamps, windows and trim are.
2. In your program, put the paint at the bottom and the lines on top. Paint on a layer between them. Leave see-through what should stay the car's colour.
3. Hide the lines and the paint, save as PNG, and choose it with **2. ADD MY PICTURE**. It takes a free place of the same car and covers all five sides. You can still put more pictures on it in the editor.

The template is laid out like the `UV` tab. Each side's name stands the way words must stand there: where `RIGHT` is upside down, so are your letters. Bonnet, mirrors and wing are the
standard ones.

Keep the picture square, 512 to 4096 pixels a side. Another shape is added with a warning, because it will not fit. Everything painted on the page is taken, lamps and number plate too.

The layout is the arcade's own page, turned over from top to bottom, because the arcade stores it upside down and letters would be mirrored. A livery for a tool that uses the page as it is
stored fits after one flip from top to bottom, and the other way round.

A livery is kept as 2048 x 2048, four times as fine as the arcade's own paint (512). A car that fills a 1080p screen then shows about one pixel of the livery for each pixel of the screen. Phones
and the Switch draw liveries at 1024 to save memory.

### An exported livery is locked

Give it a name, your own name (`MADE BY`) and a few words (`ABOUT IT`) with the editor's **NAME** button first: they go with it. The file holds only the finished picture, never the single
pictures it was made of. The picture is scrambled, and a seal covers it, the three texts and the car. Others can wear it, look at it and delete it. They cannot edit it or export it as
theirs, and a file that was changed is refused. Your own livery stays as it is, and you can go on editing it.

**What the lock cannot do:** the game's source is public, so somebody who can program can write a tool that gets past it. A screenshot of a car
can always be copied by hand too. The lock keeps a maker's name on the work in normal use; it is no real protection against theft.

### Not possible

- The Gemballa 3.8RS's aero set A has a page of its own that is laid out in another way: with that set on, the car shows no livery.
- The three Gemballas have a second, small paint page for a few parts. It keeps its paint.
- Other body kits use the same layout as the car, but a different bumper can be a little off.
- The story rivals' cars wear no livery.

## Name plates

The plate at the bottom right in a race. There is no limit to how many you have. **USE IT** picks one, and `ARCADE PLATE` at the top of the list is the game's own. No restart
is needed. `NEW NAME PLATE` starts one, a plain one or your own picture (1224 x 384 is best: sharp up to 4K; the 816 x 256 of before still works). Its
**1. SAVE THE TEMPLATE** writes `mods/nameplate/template.png`, which shows where the parts are at the start.

**EDIT** moves the parts on it: class, title, name, speed, km/h, and power with grade. Drag a part, or choose it in the row. Drag one of its squares to make it larger or smaller. A part can also be hidden.
`PUT BACK` is for one part, `PUT ALL BACK` for all of them, and `PICTURE` changes the picture.

Pictures are kept in `mods/nameplate`, as before, and one you put there by hand still works. If you have never picked one in the game, the first by name is used.

## Music

A pack is a list of songs with a name and a cover. `NEW PACK` makes an empty one. In the editor, add songs (60 at most), rename them, move them up
and down, listen to them, and choose the cover. The pack gets its own copy of each song; your own files stay where they are.

**LOUDNESS** makes the chosen song quieter or louder, from -10 to +10 dB in steps of one, and plays it while you set it. A song that is loud already may sound rough above 0.
It is only for you: an exported pack has every song at 0 again.

**Every song in a pack is an `.ogg`**, as the game's own music is. An `.ogg` (Vorbis) goes in as it is. All other songs are made one when you add them, at about 128
kbit/s: `.mp3`, `.m4a`, `.aac`, `.flac`, `.opus`, `.wav`, `.aiff`, `.wma` and `.mp4`. Mark many files at once in the file window, or add them one after the other. Each
is in the list at once, with a bar that fills until it is ready. Up to four are made at the same time, and they come into the pack in the order you added them. A file
that is damaged or no song is refused by its name, and the others go on. This runs in the background, so you can leave the screen or race meanwhile. If you close the
game, those not ready yet are lost: add them again. A FLAC or WAV gets much smaller. A song that was compressed already loses a little of its quality.

- **On a PC** this needs `ffmpeg`, which the setup uses too. Without it, only `.ogg` songs can be added.
- **On Windows** a file whose name has letters of another language than the PC's is opened by its short name. Some drives keep none: if such a file "cannot be read", rename it first.
- **On the Switch** only `.ogg` songs can be added.
- **On Android** the phone's own decoders read the song. Most phones do not know `.wma` and `.aiff`.
- A song is cut at 15 minutes. Songs bought with copy protection (`.m4p`) cannot be read.

Every pack is one more `BGM SOUND SOURCE` on a car's `METER & BGM` screen, after the arcade's three. **USE ON ALL MY CARS** sets it for the whole garage. If a pack is deleted, its
cars play the arcade's music again.

Please share only music you may share.

**The older music is gone.** The `bgm/` folder (`CUSTOM MUSIC`) and `.F3DLC` packs of type `bgm` no longer play since `v1.6.0`. The files stay where they are: make a pack and add them with `ADD SONGS`.

## Nintendo Switch

The console has no file window, so every button that asks for a file shows a list of the fitting files in `mods/files/` on the SD card (`sdmc:/switch/Fura3DXPlus/mods/files/`). The game makes
the folder when you open such a list.

1. Copy your `.f3mod` files, pictures and `.ogg` songs into that folder. It has no subfolders, and the list shows 256 files at most.
2. Press `IMPORT`, `ADD A PICTURE`, `ADD SONGS` or `CHOOSE THE COVER`, and choose with the pad or by touch. The list of songs stays open, so that you can add several one after another. `DONE` closes it.

The files in the folder stay there. Songs in other formats have to be made `.ogg` (Vorbis) on a PC first. Names are typed on the system's keyboard, with the pad too.

## For developers

A `.f3mod` is a ZIP with everything at its top level: `manifest.json` and the files it names. Every file is written by the game, but all types can also be made by hand, a
locked livery aside:

```json
{ "s3mod": 1, "type": "nameplate", "name": "My plate", "maker": "Me", "description": "", "picture": "plate.png",
  "parts": ["SPEED 92 0 1 1", "NAME -58 2 1 0"] }
```

| Type | Its own fields |
|---|---|
| `nameplate` | `picture`; `parts`: `"<part> <x> <y> <size> <1 shown, 0 hidden>"`, x and y from its usual place in the plate's 204 x 64 units, y down. Parts: `CLASS` `TITLE` `NAME` `SPEED` `KMH` `POWER` |
| `music` | `songs` (file names, in order), `titles`, `seconds` (how long each is, for the list), `cover` |
| `livery` | `car` (the pack's name, `toy_JZA80`), `fill` (a colour, `A9ADB2`), `layers`: `"<side> <picture> <x> <y> <width> <turn> <flip> <seen>"`, and `page.png`, the finished page. A locked one: `locked`, `seal` and `page.bin` |

- `s3mod` is the format's version. The key has this name in a `.f3mod` too, and the seal of a locked livery is the same, so both games read each other's files. A file with a higher one than the game knows is refused with "made by a newer version".
- A livery's layer is on a side (`LEFT` `RIGHT` `TOP` `FRONT` `REAR`: x along it and y up, in tenths of a metre) or is a painted template (`PAGE`). A pack's songs are `.ogg` files.
- `src/s3mod.c` reads and writes the files, `src/music.c` has the packs, `src/toogg.c` makes the songs `.ogg`, `src/livery.c` draws and seals the liveries, the plates are in `src/hud.c`, the screens in `src/modmenu.h`. The frontends give them a file window or the list (`app_file_list()`), and a keyboard (`app_text_hook()`).
- Texts are UTF-8. `src/anytext.c` has the system draw a word with other letters than the arcade's font has: Android's `Canvas`, Windows' GDI, Pango.
- The letters of these screens' titles are one picture, `src/uifont.h`, made by `python3 tools/uifont.py`. All else is drawn as in the other menus.
- `python3 tools/modkit.py samples <folder> [<car>]` makes one of each type, and in `bad/` files the game must refuse. It needs `ffmpeg`.
- `MT3DX_NO_MODS=1` starts the game without any mods. `MT3DX_FILE_LIST=1` shows the Switch's file list on a PC. `test/s3mod_test.c` checks the files and the lock, `test/song_test.c` the songs ([Testing](../TESTING.md)).
