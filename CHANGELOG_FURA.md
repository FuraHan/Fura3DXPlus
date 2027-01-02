# Fura3DXPlus Changelog

All notable changes and features specific to **Fura3DXPlus** (forked from [Super3DX+](CHANGELOG.md)).
For upstream Super3DX+ changes, see [`CHANGELOG.md`](CHANGELOG.md).

---

## v1.8.1 (not released yet)

### Custom maps
- **A loading page with a bar** for DLC maps and tracks. The race starts when the whole map is in; before, you drove through an empty world for the first seconds (#30). `BACK` leads to the map select, and a map that cannot be loaded says so.
- **A pack with a file over 2 GB** is refused as `TOO BIG`, no longer as `DAMAGED`.
- **A track's best lap and its times at the gates** are kept as soon as the lap ends, also when you leave before the finish (#20).
- **The map tool** keeps textures of `.obj` materials with spaces in their name or options on the texture line, and names a missing texture (#24). Its guide has the right commands (#23).

### DLC packs and modded cars
- **As many packs as you like.** Before, only 64 worked and the rest were left out (#32).
- **All your modded cars at once,** not only 31 (#32): up to 1,000, with nothing to switch on or off. If you ever have more, the cars in your garage come first. The game holds only the models near the car you are looking at, so many cars need little more memory than a few.
- **Switching a car pack on or off** no longer stops the DLC Manager for a moment. The car select changes when you leave it.

### CPU drivers
- **Toll gates:** they go through at full speed. Before, every level lost 63 to 78 km/h at each one. They also braked before every split in the road, for a bend that was not there (#4).
- **At a split** they change sides only when the leader clearly has (#7). They no longer wait off the gas behind a car that stands still (#6).
- **Traffic:** they misjudge where a car is by one lane at the most (#8).
- **In a LAN versus,** a car that the AI drives finds the others in bends and far ahead too (#5).
- **Less work at once with 12 cars:** the drivers look at the road one after the other (#9).

### Saves
- **Export and backup hold the same files,** with the DLC times, ghosts and mod settings (#11). A file that cannot be read stops the export and is named. Older versions refuse an export with the new files as damaged, so update both devices first.
- **DLC times and which packs are on** were not always saved on Windows (#10).
- **Android: `GAMEPLAY > SAVE DATA > IMPORT GAME DATA`** takes new game data in the app without data. You no longer have to clear the app's storage, and your save stays (#19).

### Controllers and PC
- **A controller that is switched off or runs empty** lets go of all its buttons and pauses the race. LAN and online races go on (#17, #22).
- **One Joy-Con held sideways:** `+` and `-` pause, the stick press changes the camera (#29). If you gave these two buttons functions of your own, set them again: they have changed places.
- **Switch:** a controller that comes or goes while the system keyboard is open is noticed (#27).
- **Dragging with the right mouse button** works in the car viewer (#15).
- **Recording:** a new window size ends the recording with a message. A photo that could not be written says so (#16).

### Online and servers
- **Switch: online works with a new card.** The server browser said `CHOOSE A CARD FIRST` with a card chosen, and exporting a livery failed (#31).
- **Leaving a game you host** no longer waits for the router. Routers that only take lasting openings work too (#25, #26).
- **When the relay refuses,** the game asks three times and then shows the reason (#28).
- **Time attack runs that could not be sent** are sent again later, for as long as the game is open (#18).
- **Your own server:** one slow client no longer holds up the others (#12), a banned card's run cannot be downloaded (#13), and behind a proxy the address is the one the proxy saw (#14).
- **Android:** other devices find a LAN game hosted on a phone more reliably (#34).
- **Relay:** a player who drops out of a race and comes back is connected to the others again (#35).
- **Players in the same house** find each other more often in an online game (#36). Your own server needs the update for it.
- **Switch:** the keyboard for an address shows what today's room codes look like (#38).
- **Guide:** how to open the firewall on a Linux PC that hosts, and how to join when the search finds nothing (#39, [Versus](docs/VERSUS.md)).
- **The Cloudflare server works without R2,** which asks for a payment card. Crowns, ghosts and time attack runs are then saved in its database (#33). On a server you already have, run `npm run db:remote` before `npx wrangler deploy`.

Checked by script on Linux, and the servers and the network parts with their own tests. Not tried yet: a Switch, a phone, a real Windows PC, and a real router.

---

## v1.8.0 (2027-01-01)

### Modded cars
- **Cars from Assetto Corsa mods,** with their own model, paints, name, badge, engine sound and dials. A new program, the [Fura3DXPlus Car Converter](https://github.com/FuraHan/Fura3DXPlus-CarConverter), makes a car pack from a mod on Windows, Linux or Android ([Modded cars](docs/features/CUSTOM_CARS.md)).
- **Each manufacturer has a button** in the car select, beside the arcade's. Its cars stand there, and all cars slide in when you move from one to the next.
- **A modded car drives as one of the arcade's,** and its gears are numbered as in the newer Wangan games: 8 gears are 3 to 8.
- **Or with its real gears, 1 to 10** (`GEARS`), in NPC Versus, Local Multi, time attack and free driving. It is as fast as with the arcade's gears. Time attack keeps these runs in a ranking of their own.
- **In a versus,** friends who have the same mod see each other's car, whatever they called it. Everyone else sees the arcade car it is based on.
- **Characters who run:** a pack can hold one in place of a car, with footsteps for an engine.

### DLC Manager
- **Import many packs at once,** on PC and Android. It says which one failed and why.
- **A page with progress bars while packs are unpacked,** at the start, on `RELOAD` and on `IMPORT`. The screen stayed black before, for long on a Switch. A pack that fails is named with the reason, and the page waits for a press.
- **`IMPORT` and `RELOAD` are at the top** of the list, so you no longer scroll past all packs.
- New packs, and packs you switch on, off or delete, take effect at once.

### Sound in local races
- **You hear the other cars** in NPC Versus: the three nearest, louder when they are close, from the side they are on (#3). `VOLUME > OTHER CARS` sets how loud, 0% is off.
- **Free Cam and watched races:** the car you follow is heard from where it is, with its own tyres, brakes and hits. It gets quieter far away, never silent.

### Icon and test version
- **A new default icon** on Switch and Android: a white F3 with a red glow. A picture of your own stays.
- **The [test version](docs/dev/TEST_VERSION.md)** now has tests you play by hand too, and shows only those still open on your device.

### Fixed
- **Story dialogue stayed on screen in a local race** after you left a story race in the middle of a line (#2).
- **Split screen used your `KEY LAYOUT` for a full screen,** so consoles and keys lay over the cars (#2). It has the default layout now. NPC Versus keeps yours.
- **Stutter from the title to the main menu** on Windows and Linux, found by kaiffu. The game waited for the graphics card in every frame, also when nothing was left to load. On fast screens the menus now finish loading in seconds.
- **Free Cam: red tail light trails in the air,** where the rival would be in the race's own view. They are on the cars now, from every side.
- **`SPEED UNIT: MPH` turned parts of the race HUD white.**

Tested by hand on a Switch: modded cars with their own gears, the page while packs are unpacked, the sound of other cars, the start, and the fixes for story dialogue, the Free Cam's trails and MPH. On an Android phone only the car select, the engine sound and the sliding cars were tried; the rest ran by script on Linux. Windows and Android build, Full and Lite. Not tried yet: the stutter fix and the converter on a real Windows PC. macOS was not built.

---

## v1.7.3 (2026-12-30)

### Team battles
- **2 to 6 teams in NPC Versus and Local Multi,** with 4 to 12 cars in teams of the same size. A team wins by points for every place, or by the first car home ([Team battles](docs/features/TEAM_BATTLE.md)).
- **CPU teammates work together:** they do not attack or block you, and let you through when you are faster.
- **The teams are on the HUD:** a box with your nearest teammate, a list of all teams, green arrows on the minimap, and names in the team's colour.
- **Random start order and random parts** for the cars, each with its own row. `FIXED` and `STOCK` bring the old race back.

### New screens in local races
- **The cars come in larger** before a race of 2 to 4 cars too: half the screen each for 2, a lane each from 3 on. On a fast screen they move at its own rate ([Race screens](docs/features/RACE_SCREENS.md)).
- **A short list** under your place shows the leader and the cars around you.
- **A result page** after the race: the winner in large, everybody else with the metres they were behind. `Continue?` comes up on top of it.
- LAN and online versus, Ghost Battle and Lite keep the arcade's screens.

### Speed
- **Benchmark:** `EXTRAS > BENCHMARK` drives the same three races every time and gives you a report to share ([Benchmark](docs/features/BENCHMARK.md)). A Switch in handheld mode holds 60 FPS in all three.
- **`RESOLUTION SCALE` and `DYNAMIC RESOLUTION`** work in split screen and NPC Versus too, on PC and Android. The HUD stays sharp.
- **Much shorter loading before a local race on Switch.** It took 20 seconds or more every time. A map that is already in is no longer loaded again.

### Watching a race
- **`RACE HUD`** shows the race as the followed car's driver sees it, with its dials, place and map. D-pad up or `G` changes between that and the cameras ([Cameras](docs/features/CAMERA_MODES.md)).

### Fixed
- **Switch: the start video was black.** It plays now.
- **Switch: the Free Cam showed the names of an Xbox pad.** It shows the console's, and those of a single Joy-Con held sideways. A single Joy-Con cannot fly the Free Cam: it has only one stick.
- **Arrow boards at every junction** after a story race with a cutscene, on every platform. They stayed in the races after it too, time attack included.
- **Switch: blue noise on Nagoya's road.**

### For testers
- **A test version** installs beside the game, plays its tests by itself and asks what you saw: `python3 build.py test` ([Test version](docs/dev/TEST_VERSION.md)).

The test version ran on a Switch, an Android phone and a Linux PC without a fault. The last changes (`Continue?` on the result page, the start video and the button names) came after it and were tried on Linux and a Switch. Windows builds, but this version was not played there; macOS and 32-bit Android were not built.

---

## v1.7.2 (2026-12-29)

### Downloads on GitHub
- **Every version now has a release** with its change log and source code. There are no game files and no finished game in it: the game is built on your computer from your own dump.

### A new Setup app
- **Ready to start:** `setup-gui.exe`, `setup-gui-linux` and `setup-gui-macos` are in the main folder, in a clone too. `setup.bat` and `setup.sh` open the text menu.
- **Four pages:** Game, Build, Tools and Log, in the look of the game's menus. It says which version of the game you chose, or what is wrong with the folder, and which tools are missing ([Setup app](docs/features/EDITIONS.md#4-setup-app-toolssetup_gui)).
- **A real progress bar** with the time left, while converting too. `Stop` ends everything that was started.
- **When a build is done,** it says what to do with each platform, and `Play` starts the game on this computer.
- **New versions:** the app looks for a newer release on GitHub when it starts, and `Update` installs it. Your game, data and saves stay as they are. The text menu asks the same.
- **Already converted?** It takes the data, saves and mods of an earlier Fura3DXPlus or Super3DX+, or the data zip made for Android, so the game is not converted twice.
- **Export and Japan version:** add either one first. Both together make the English game with the three Gemballa cars.
- **The text menu** asks for the edition, takes over an earlier build, and offers the Export version when you start with the Japan one.

### Android without a PC
- **The Termux script** builds the newest release and asks for the edition, and which game you want when both versions are there. Started again, it updates, changes the edition or the game, frees space, or removes everything ([steps](docs/ANDROID_ON_DEVICE.md)).

### Fixed
- **Converting the Export version crashed** with `module 'build' has no attribute 'ask_gemballa'`, in `v1.3.6` to `v1.7.1` ([#1](https://github.com/FuraHan/Fura3DXPlus/issues/1)).
- **Touch in NPC Versus:** the keys did nothing, and your key layout and steering were not used. With 2 players side by side, the keys were outside the picture.
- **The music page** could open on `NO BGM` after a car with a longer list of songs, and the race was silent.
- **Updating the data** of an earlier version converted the whole game again since `v1.7.0`. Now only the parts that changed are made again.
- The old Setup app forgot your game folder, and an update with an empty Gemballa field took those cars out.
- **Switch builds on Windows** need nothing installed by hand any more. The setup downloads the compiler and the Switch libraries itself, as on Linux, and builds without MSYS2 or `make`. Before, it named a command that Windows does not have (`dkp-pacman`).
- `build.py update`, and the notice that your game is too old for an online server, led to Super3DX+ instead of Fura3DXPlus. `setup.bat --cli` ended with an error.

Tested on Linux: the Export version with and without the Japan one, and the Japan version alone, each converted and built from a fresh copy. Windows, Switch and Android builds compile. The Windows Setup app ran in Wine only. Not tried yet: the setup on real Windows and macOS computers, the Termux script on a phone, and the touch fixes on a phone.

---

## v1.7.1 (2026-12-29)

### Before a race of 5 cars or more
- **The cars drive in** on the list, with the arcade's own animation, and no longer slide in sideways. A lane in the car's paint follows each one and shows the driver, the car's logo and its HP. OK or a tap still skips it ([Big races](docs/features/BIG_LOBBY.md)).
- Races of up to 4 cars keep the arcade's screen.

### NPC Versus has moved
- **It is a disc in `Single Player > Versus battle`,** left of `LAN versus`. BACK, also after a race, returns to it. Its row in Local Multi is gone.

Seen on Linux only. Not run on a Switch or a phone yet.

---

## v1.7.0 (2026-12-29)

### Races of up to 12 cars
- **NPC Versus and Local Multi race up to 12 cars,** at most 4 of them driven by people. All cars meet the same traffic and take the same way at a junction. LAN and online rooms still hold 4; more comes in a later `v1.7.x` ([Big races](docs/features/BIG_LOBBY.md)).
- **The three boxes at the top** show the leader, the car ahead of you and the car behind you, each with a word that says which.
- **CPU levels:** with 4 CPUs or more you set the lowest and the highest level, and each CPU draws one between them.
- **`RANDOM` on the brand select:** the game picks the car. Choose a few CPU cars yourself and leave the rest to it.
- A race of up to 4 cars drives as before. There is no replay of a bigger one, and none on DLC maps.
- Not run on a Switch yet, and the speed with 12 cars is not measured on Switch or a phone.

### Before a local race
- **No more frozen picture.** The course's page and the cars coming in cover the loading, in split screen too. Up to 4 cars have the arcade's screen; with more, all are on one screen with name, brand, model and HP. OK or a tap skips it.
- **With CPUs only,** the menus before the race are one full screen, whatever `VIEW MODE` says.

### Spectator mode and Free Cam
- **`AUTO FOCUS`** in the camera's settings changes the car by itself: the first, the last, the next every 10 seconds, or any.

### Fixed
- **NPC Versus: the controls were dead after `NEW RACE`.**
- **Android: a phone's own sensor could count as a controller,** take the first player's seat and lock touch out. Now a device needs real buttons and a stick, or a button press, to get a seat.
- **Android: touch in split screen** works for each player by itself. A controller hides the touch keys of its own view only, and a touch there brings them back.
- **Android: the phone's BACK** goes back in the local menus and pauses a local race.

---

## v1.6.2 (2026-12-28)

### Free Cam, replay and spectator mode
- **A new screen:** the cameras are in four groups at the top, the scene's buttons on the left, zoom at the bottom, and the shutter where a phone has it. The keys are on the buttons.
- **Fourteen cameras in place of five.** New: a **drone** with real weight, an **FPV** racing drone, cameras **mounted** on the car, a **chase car**, a **helicopter**, a **tripod**, a camera **path** you lay out yourself, a **director** that changes the camera for you, and **showcase**. The old `DRONE` is now `FREE`, with arrows on a touch screen.
- **The chase car has an ACE at the wheel.** Nobody sees it, it touches nothing, and it keeps pace beside, ahead of or behind your car.
- **Cameras no longer go through things.** The flying ones slide along the road, walls and cars; the others come closer when something is in the way. `COLLISION` in the settings switches it off or on for each camera; it starts off for the helicopter only.
- **Trackside** stays 6 to 8 seconds at a place, however fast you go. It used to change places every second or two.
- **Settings:** a drone pilot's sticks, inverted sticks for the drones, and a hand's sway over any camera. All are remembered.
- **Changed buttons:** on a pad `X` opens the list of cameras, `LB` + `RB` opens the settings (it was auto drive) and `ZL` + `ZR` is the camera's own button (it was the CPU's level). In a replay the D-pad up and down is the speed.
- Not run on a Switch or a phone yet. [Cameras](docs/features/CAMERA_MODES.md)

### The camera of a standing car
- **SHOWCASE:** stop for 6 seconds (or press `B` / `SELECT`) and slow film shots show off your car, with soft fades, black bars and its name. It used to turn round the car, very close. `OPTIONS > GAMEPLAY > SHOWCASE CAR NAME` hides the name.

---

## v1.6.1 (2026-12-28)

### Menus
- **Highlighted buttons keep their shape:** with a controller, `FREE DRIVE`, `TRAFFIC`, `START` and the other buttons in the bottom bar turn orange just as they do under a mouse or finger. They used to become a square brown box.
- **One button look:** the pause menu's `FREE CAM` and `REPLAY`, the Free Cam, Mods, the DLC Manager, the key bindings' tabs and the car viewer have the same rounded grey buttons as the other screens. Nothing has moved.
- **DLC maps and courses slide** when you go to another card, as the normal areas do. They used to jump.

---

## v1.6.0 (2026-12-27)

### Mods
- **Your own liveries, name plates and music**, each with its editor in the game: `EXTRAS > MODS`. Share them as `.f3mod` files. Super3DX+'s `.s3mod` files can be imported too ([Mods](docs/features/MODS.md)).
- **Liveries:** place, size and turn pictures on the car itself, on every side or on the arcade's own paint page, or paint a template in your own program. 64 for each car. An exported livery is locked: others can wear it, not edit it.
- **Name plates:** your own picture, and every part of the plate can be moved, resized or hidden.
- **Music packs:** up to 60 songs with a name and a cover, chosen on a car's `METER & BGM` screen. On PC (with `ffmpeg`) and Android songs of most formats are converted when you add them.
- **Only you see and hear them.** Nothing is sent in LAN or online versus, and music packs do not play there. They do play in NPC Versus and Local Multi.
- **On Switch** the game lists the files you put in `mods/files/` on the SD card. Songs have to be `.ogg` there. Not run on a console yet.

### DLC packs
- **The DLC Manager is in `EXTRAS`** now, beside the car viewer and the mods. It used to be in `OPTIONS`.

### Removed
- **`CUSTOM MUSIC` (the `bgm/` folder) and `.F3DLC` music packs.** Music packs in `MODS` replace them. Your files stay where they are: add them there with `ADD SONGS`. A car that used them plays the arcade's music. The manager still lists an old music pack, so that you can uninstall it.

---

## v1.5.2 (2026-12-26)

### DLC packs
- **A damaged pack is refused as a whole.** Every file in a `.F3DLC` is checked before anything is installed. If one is damaged, nothing is installed, the version you already have stays, and the archive is kept. It used to be listed as installed with that file missing, and the archive was deleted.
- **Damaged maps and models can no longer crash the game.** The collision (`.wcl`) and model (`.wpk`) files are checked when they are loaded.
- **Uninstalling removes only the pack.** If its folder holds a link to another folder, only the link goes.

### Removed
- **The DLC Kit** (`f3dlc` and its window). Packs are made with the Python tools and the Blender exporters ([maps](docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md), [courses](docs/features/CUSTOM_COURSES.md)). Packs made with the Kit still work.

---

## v1.5.1 (2026-12-26)

### Menus
- **Bigger on a phone:** with the touch HUD every list has large rows and larger help text. Long lists scroll instead of being squeezed onto one page (Local Multi, Experimental Lab, options).
- **Smooth scrolling:** a list follows your finger and glides to a stop. The mouse wheel works too. Swipe sideways on courses, areas, cars, the garage, DLC maps and modes.
- **Highlight first:** with a controller, `FREE DRIVE`, `OPEN ROAM`, `TRAFFIC`, `DLC MAPS`, `SPAWN` and `TIME` light up and wait for `A`. Up, Down and the view button no longer open or change anything by themselves.
- **`START` and `LAUNCH`** are always in view in the bottom bar. Up from the first row reaches them.
- **Clearer:** the selected row is tinted, and what your finger presses lights up. Sliding off cancels.
- **BACK goes one step back:** from the garage to Single Player / Local Multi / Experimental Lab, or to Local Multi if you came from `NPC VERSUS`. It used to jump to the main menu. The versus and game mode selects keep the disc you were on.
- **`START` and `LAUNCH`** no longer stay lit when you come back to their page.
- **Leaving a DLC map or course** returns to the DLC list. Free Drive opened from the Lab returns to the Lab.

### Local Multi and NPC Versus
- **Choose the CPUs' cars** (`CPU CARS` / `RIVAL CARS: CHOOSE`): maker, car and colour for each, on the usual screens ([`LOCAL_MULTIPLAYER.md`](docs/features/LOCAL_MULTIPLAYER.md)).
- **Choose the course, or not** (`COURSE: CHOOSE` / `RANDOM`). With no human player you can choose it as well.
- **BACK on the course cards** takes your vote back, or lets 1P open the cars again. It did nothing before.
- **The start rolls:** once the area is decided, the names of its starts flick past and stop on the one you race from.
- **Fixed:** in NPC Versus' full-screen menus taps did nothing, so the course could not be chosen by touch or mouse.

### From Super3DX+ v1.3.3
Everything in its change log ([`CHANGELOG.md`](CHANGELOG.md)) except its Lite app for Android. The main points:
- **Time attack rankings:** a `RANKING` pill on the course select, for pad, touch and mouse. Holding the chosen course card opens it too.
- **Story:** choose the time of day and the music of a chapter.
- **Steering:** `STEERING AUTO-CENTER`, and `SENSITIVITY` and `CURVE` for the touch steering buttons. They count for every player in split-screen.
- **Aura:** its colour follows how you drive in LAN and online versus.
- **Versus:** register a new car from the lobby. The pause menu's autopilot drives at 120 km/h at most.
- **Your own name plate:** a picture in `mods/nameplate`, also on Switch and Android.
- **More:** `MENU MUSIC VOLUME`, `REFUSING CHALLENGERS`, time attack runs over 10 minutes are kept, crash reports in the log (PC).

Different here: `FREE DRIVE` keeps its pill, and Super3DX+'s Lite app is left out. This fork's Lite is another edition ([`EDITIONS.md`](docs/features/EDITIONS.md)); for old phones there are Mini and Micro.

### PlayStation 3, PSP and web have their own repositories
- [Fura3DXPlus-PS3](https://github.com/FuraHan/Fura3DXPlus-PS3), [Fura3DXPlus-PSP](https://github.com/FuraHan/Fura3DXPlus-PSP) and [Fura3DXPlus-Web](https://github.com/FuraHan/Fura3DXPlus-Web), with their source, guides and tests. Clone one into the root of this repository to build it.
- The Setup GUI and `setup.py` no longer build PS3 and PSP. Mini and Micro are for Android.

### PSP (experimental)
- **Faster:** about 30 frames a second on most courses, about 26 in the busiest parts of the Wangan and Yokohane lines (it was about 10). Measured in an emulator slowed down to a PSP Go's speed, not on a console yet.
- **No more stops** of half a second while the road ahead loads.
- **Fixed:** arrow boards and walls that stood across the road where there are none, on every map.
- The program and the `data` folder are both new and belong together.

---

## v1.5.0 (2026-12-25)

### CPU drivers
NPC Versus, the CPU seats of Local Multi, the Free Cam's `AUTO: CPU` and the AI driver of LAN versus ([`AI_NPC.md`](docs/features/AI_NPC.md)).
- **As fast as real players:** ACE drives like the best recorded ghosts of 3DX+. It still drives a real car, so a ram throws it off.
- **Every level drives flat out**, as people do. The lower ones make more mistakes instead: they misjudge traffic and clip it, see it late, run wide in bends. Each level is a clear step.
- **Rivals tuned after your car** in NPC Versus: EASY clearly under your tune, NORMAL a little, HARD the same, EXPERT and ACE fully tuned.
- **`VERSUS BOOST: OFF` is really off:** the arcade's own help for the car behind was always on before, in split-screen too. With `ARCADE`, CPUs also make fewer mistakes when they are far behind you, and more when they are far ahead.
- **LAN versus:** the AI driver of a machine that joined no longer overlooks the host.
- **Traffic is back** in NPC Versus and Local Multi after an online game with `TRAFFIC` off. That rule used to stay set.
- **Attack:** they no longer brake behind you. They pull out, try the other side when you cover it, and push when there is no way past.
- **Defence:** good drivers block, take the inside before a bend, and lean on a car beside them.
- **Style:** each driver is cool or wild with rivals, smooth or rough with traffic and walls. Beginners are cool and rough, ACE is wild and smooth.
- **They see the road ahead:** walls, splits, bridge piers, toll gates and traffic. The pack goes to the leader's side at a split instead of into the barrier. Nobody pushes a traffic car for long, or crawls beside one after touching it.
- **A level for each CPU**, in Local Multi and NPC Versus, and **RANDOM**, which nobody is told.
- **Power and handling** split as the fastest 3DX+ ghosts have it on each course.

### Spectator mode
Local Multi with no human player: `VIEW MODE: SPECTATE` ([`CAMERA_MODES.md`](docs/features/CAMERA_MODES.md)).
- **One full-screen camera** on the race of the CPUs: drone, orbit, follow, the car's own or from the side of the road.
- **Change the car it follows** with `[` `]`, D-pad left / right, or a tap on `CAR`. A line shows its place, speed and way left.
- **The Free Cam of NPC Versus** can follow the rivals too.

### PSP and web
- **PSP:** runs on a real console, at about 5 to 15 fps in a race. The car select loads the car in front first, so it should no longer stay at `NOW LOADING`. The city and the cars are sent to the graphics chip in a faster way (gain on a console not measured yet), the race shows behind the pause menu, and screens fade again.
- **Web:** starts faster (about 1.5 s from Play to the title).

---

## v1.4.2 (2026-12-24)

### Synced with upstream Super3DX+ v1.3.2
Everything in [`CHANGELOG.md`](CHANGELOG.md) under 1.3.2, in Full and Lite. Versus stays on protocol 182: it races `v1.3.6` to `v1.4.1`.
- **Rivals on the minimap** as pink arrows, also in NPC Versus and Local Multi, where every seat has its own.
- **Gemballa gull wing doors**, rims that fit their tyres, and smoother car select screens.
- **STORY DIALOGUE** (GAMEPLAY): ON, INTROS ONLY or OFF.
- **The right stick can be bound** (KEY BINDINGS), on Switch too. Free Cam and the car viewer still use the stick itself.
- **Update your data:** the setup redoes the cars and the extras (a few minutes), not everything. Old data still runs, without the doors and the new rims.

### Desktop
- **A window taller than 4:3** (half the screen, a tiled window) keeps its size, with the picture in the middle.

### PlayStation 3 and PSP (experimental)
- **PS3:** the wrong, flickering textures seen on a real console should be gone. Not yet confirmed on a console.
- **PSP:** a zip of the game's folder for real consoles, which the firmware gives enough memory, and a message at the start when memory is short.
- **PSP:** the game waits for the graphics chip before it reuses memory.
- **Setup GUI and `setup.py`:** build the PS3 (Mini, Micro) and PSP (Micro) versions, on Linux.

### Web version (experimental, sources only, added after the `v1.4.2` tag)
- **The Full edition in a browser**, on a PC or a phone: every offline mode, from your own data, kept on the device.
- **Versus** for 2 to 4 players of the same web host. How to build, host and connect: [Fura3DXPlus-Web](https://github.com/FuraHan/Fura3DXPlus-Web).

---

## v1.4.1 (2026-12-24)

### PlayStation 3 and PSP ports (experimental)
- **PS3:** Micro and Mini. **PSP:** Micro (64 MB models). As an ISO or a program, built from your own data: [Fura3DXPlus-PS3](https://github.com/FuraHan/Fura3DXPlus-PS3), [Fura3DXPlus-PSP](https://github.com/FuraHan/Fura3DXPlus-PSP).
- **Tested in RPCS3 and PPSSPP only**, not on a real console. No LAN or online.
- Other platforms: the same game as `v1.4.0`.

---

## v1.4.0 (2026-12-21)

### Fura3DXPlus Micro, Setup GUI
- **Micro:** Lite's features with Mini's smaller data, its own app (`Fura3DXPlus Micro`, Android).
- **Setup GUI and `setup.py`:** build Mini and Micro, and choose scenery, car textures, videos and music bitrate.
- **Data zip:** every Android edition can be a small APK plus a data zip to import on the device.

### Fura3DXPlus Mini
- **New edition** for old Android phones and TV boxes: the full game, its own app (`Fura3DXPlus Mini`), data a sixth of the size ([`docs/features/EDITIONS.md`](docs/features/EDITIONS.md)).
- **`tools/mini.py`:** makes it from the converted data (3.2 GB to 507 MB). Without loss: packs, menus and car dials are compressed. With loss, each switchable: no city buildings, night races on the day map, half-size road, wall and car textures, 64 kbps music, no videos, 20 Ghost Battle starters an area.
- **Engine:** reads compressed `.wpk` packs (`WPZ1`), packed menu animation tables and car dials (`WMZ2`), and uses the day map where a night map is missing.
- **Icons:** Lite and Mini carry a corner ribbon, also over a custom icon.
- **Tested:** all four editions.

### Fixed
- **Android arm64 crashed at launch** (`cannot locate symbol "eglGetDisplay"`) in every build since `v1.3.2`: the OpenGL ES 2 fallback had replaced the Vulkan start-up. It now sits in the OpenGL ES build (armv7, `--novk`), where it was meant to be.
- **Story race set to 999 km:** leaving `FREE DRIVE` after hosting failed kept its endless goal for the next story race.
- **Buttons only touch or mouse could reach** now work on a controller: `DLC MAPS` and `TRAFFIC` (UP / DOWN), the DLC Manager's filters (LEFT / RIGHT), the touch layout's `-` `+` `RESET ALL`, the Free Cam's `CPU` and the replay's `FROM START` (ZL + ZR).
- **Special Vehicles on low-memory devices:** neighbour car models were loaded and freed over and over.
- **Packages** no longer contain `build-info.json` (the builder's own folder paths); `tools/leftovers.py` stops a package that holds a save, log or home path.

---

## v1.3.6 (2026-12-21)

### Sync with upstream Super3DX+ v1.3.1
- **From upstream** (details in [`CHANGELOG.md`](CHANGELOG.md)): EXTRAS menu with a car viewer, lobby host hand-off with KICK / MAKE HOST and live ping, typed lobby passwords, arcade race wheels (`GRAPHICS > RACE WHEELS`), scrolling option pages, YACardEmu card import, faster setup, on-device Android build in Termux.
- **Fura:** the Termux build and the ready-made Android parts use the Fura app ids, Full and Lite; card import reads the shared `output/` folders.
- **Crossplay:** `VS_BUILD 182`, as vanilla 1.3.1. Older builds cannot join.
- **Fixed:** the Android armv7 (OpenGL ES) build did not compile.
- **Rebuild the data:** `phys.img` and the binary must come from the same conversion.
- **Tested on Linux only.** Switch, Android and Termux are not hardware-tested.

---

## v1.3.5 (2026-12-20)

### Fura DLC Kit, custom map minimap, sky and fog
- **DLC Kit:** `f3dlc` CLI and GUI to create, validate, pack and edit `.F3DLC` packs, mesh import without Python, BGM track lists, Blender course exporter (`docs/features/DLC_KIT.md`).
- **Minimap:** custom maps and tracks draw their `minimap.png` in the arcade's minimap window, with the car and the track gates.
- **Sky and fog:** packs can carry their own day / night skies and a `fog` setting.
- **Fixed:** the top speed could read `999` after a reset or RESTART on a custom map.
- **Fixed:** hidden rival cars (such as the Blackbird) could start on their side, or crash, on custom maps.
- **Fixed:** the DLC packers ignored glTF node transforms, miscounted negative `.obj` indices and drew minimaps mirrored.
- **Tested on Linux only.** Switch and Android are not hardware-tested. Saved replays are not in this release.

---

## v1.3.4 (2026-12-20)

### Upstream sync: Super3DX+ v1.2.4 and v1.3.0
- **No built-in online server (both editions):** the server list starts empty; add one by address under CHANGE SERVER.
- **Online (from upstream, both editions):** server browser, direct connect with room codes, hole punching and relay (STUN / TURN), room password and kick, Ghost Versus Battle, time attack ranking and save export. Versus builds as `180`, so it plays with vanilla builds. See [`docs/GHOST.md`](docs/GHOST.md) and [`CHANGELOG.md`](CHANGELOG.md).
- **Versus select** is upstream's three discs (LAN, server browser, direct connect). **NPC VERSUS** moved to the Local Multi hub (Full edition).
- **Kept from Fura:** ZeroTier hosting beside the normal socket (online traversal uses the normal socket), the junction drop fix, DNS hostnames in the address field, camera and HUD options, DLC and Free Roam.
- **Switch:** the online services use `switch-curl`. Run the Switch dependency setup again (`tools/setup_switch.py`) to get the package.
- **Data:** the converted game data changed upstream, so existing data is converted again.
- **Fixed:** Ghost Versus Battle could stay on NOW LOADING before the race when the rival's car had a paint that was not loaded yet (also present upstream).
- **Sources:** upstream's `server/` and `server-py/` (the server code) are included.

---

## v1.3.3 (2026-12-19)

### DLC courses (Full edition)
- **`DLC COURSES`** on the time attack's course select (UP or a tap; TAB is the traffic key there): a carousel of course packs ([`CUSTOM_COURSES.md`](docs/features/CUSTOM_COURSES.md)).
- **Tier A custom routes:** a stretch of a stock city's road (city, area, start, length, time of day, traffic) run by the arcade's own time attack; their name, record boxes and result page are the pack's own, kept in `dlc_times.txt`; the stock C1 records and ranking are untouched. A UI reference for the course HUD and result pages is in `ui-reference/` (47 to 51).
- **Tier B scratch-built tracks:** a `WPK2` + `WCL2` road on the NATIVE custom-map physics with gates: laps, in-order checkpoints, split deltas against the best lap, best total and best lap kept, pause `RESTART`. The HUD is the arcade time attack's boxes (`LAP n / N` in place of the distance, `TOTAL TIME`, a `LAP TIME` row per lap); the finish ends the race like a goal (`FINISH`, the stock result page with a `SECTION` row per lap, then the menus).
- **`tools/pack_custom_course.py`:** Tier A manifests, Tier B packs from a `.glb` / `.obj` and `route.json`, and an original sample circuit (`--make-sample`).
- Test hook `MT3DX_COURSE=<idx>[,<night>]` (with `MT3DX_GOTO=60`); gate test `test/track_test.c`.
- Docs no longer name third-party games.
- **Removed:** the `T` key's Open Roam teleport to the next spawn (it clashed with the AT / MT key); the SPAWN pill and `R` (reset to road) stay.
- New [`docs/dev/BUTTON_MAP.md`](docs/dev/BUTTON_MAP.md): every key and button already in use, to check before binding a new one.

## v1.3.2 (2026-12-19)

### Replay, gallery photos and QoL (Full edition, `v1.3.2`)
- **NPC Versus replay:** the replay (and the new pause pill) also works in a one-human NPC Versus race.
- **Replay:** a single-player race is recorded (30 Hz, the newest 10 minutes, about 1.6 MB a minute of memory; `OPTION > GAMEPLAY > REPLAY RECORDING`, on by default). A **REPLAY** pill beside FREE CAM on the pause menu opens it over the held scene: play / pause, `0.5×` `1×` `2×`, a timeline to scrub, `FROM START`, and the cameras `DRIVEN`, `TRACKSIDE`, `DRONE`, `ORBIT` and `FOLLOW`. It is the Free Cam in a replay mode, so pad, keyboard, mouse, touch, `HIDE UI` and the photo / record buttons all work. Leaving returns to the pause menu with the race as it was. Saved `.f3rep` files and a browser are planned, not built. Details: [`docs/features/REPLAY_SYSTEM.md`](docs/features/REPLAY_SYSTEM.md).
- **Gallery photos:** a Free Cam photo is also put in the Switch Album and in Android's `Pictures/Fura3DXPlus` (Android 10 and later). Video stays PC only.
- **FPS COUNTER: FPS + MS** (debug options), **SPEED UNIT: KM/H / MPH** (gameplay options, the digital speed; the dials stay in km/h), **camera distance per camera** (`V` sets it for the camera in use, the option is the default), **BACK UP SAVE** (options: the save files copied to `backups/<date>`, the last 5 kept).
- New: `src/replay.c`, `src/pose.c` (smooth motion's pose blend, moved out of `app.c`), `test/replay_test.c`. Options file lines `speedunit`, `replayrec`, `chasedist2`.
- Switch and Android build; their runtime (replay, Album, gallery) is not hardware-tested yet.

### Free Cam (Full edition)
- **Free Cam from the pause menu:** a **FREE CAM** pill under the pause discs (down from the discs, or tap it) in single-player races: not in versus, local matches, story races or the 10-in-a-row, and not in Lite. The scene starts **frozen** and a `SCENE: FROZEN / MOVING` toggle runs it.
- **Three modes:** `DRONE` (free flight with a drone's inertia), `ORBIT` (round the car) and `FOLLOW` (a drone parented to the car, for watching it drive). Switching keeps the camera where it is.
- **Camera tools:** FOV zoom, roll with a `LEVEL` reset, three speed levels, `RESET` (back behind the car), `HIDE UI`.
- **AUTO drive** (while the scene runs, stock roads only): `PILOT` is the arcade's own smooth pilot, the one that drives after a time attack's goal. `CPU` is the versus CPU driver (`src/ai.c`) at the local match's CPU difficulty. `OFF` lets the car roll on its own.
- **Controls:** a pad uses a drone's two-stick layout. A keyboard uses `WASD`, `Q` / `E`, the arrows or a right mouse drag, and the wheel for zoom. Switch handheld and Android get floating twin-stick touch controls, `UP` / `DOWN` buttons and tappable pills. The Android back key leaves it. Full list in [`docs/features/CAMERA_MODES.md`](docs/features/CAMERA_MODES.md) §5.
- New: `src/freecam.c` / `freecam.h`, `car_cam_lookat()` (`src/car.c`), the pause pill (`src/menu.c`), `ai_drive()` shared by the versus AI driver and the Free Cam (`src/app.c`). Test hooks `MT3DX_FREECAM`, `MT3DX_FREECAM_AUTO`.
- Switch and Android build; their runtime is not hardware-tested yet.

### Free Cam: adjustments
- The Free Cam controls and the pause menu's FREE CAM pill now follow the port's list style (`ui-reference/`).
- **HIDE UI is now fully clean:** no button is left on screen. Tap the side edge once, or tap twice anywhere, and a `SHOW UI` button appears for 3 seconds (`Y` / `H` still toggle).
- **Offered in every single-player mode:** time attack, story, 10-in-a-row, free drive, Open Roam and the lab. AUTO is off (`N/A`) on DLC maps and in story and 10-in-a-row races.
- **Smoother AUTO:** the pilot's gas follows its speed shortfall at a limited rate, and the CPU's gas is eased, so neither snaps on and off (no more exhaust and turbo sound chatter). The pilot's change also applies to a paused versus race's pilot.
- **CPU level pill:** `EASY` … `ACE`, `ACE` to start.

### Free Cam: capture, sound, NPC Versus
- **Camera buttons on the right** like a phone camera: a shutter and a record button (touch), `START` / `SELECT` on a pad, `P` / `R` on a keyboard. Pictures and videos are clean (no Free Cam UI) and go to `<save>/captures/photos/` and `<save>/captures/videos/`. Video is PC only for now (ffmpeg H.264, or a PNG frame folder without ffmpeg). New `src/capture.c`.
- **AUTO on a pad moved** to `LB` + `RB` together (`SELECT` is now record, `START` photo; `B` exits).
- **Hide UI hides the sticks** too.
- **Frozen scene is music-only:** all game sound stops while frozen.
- **Free Cam in NPC Versus** (Versus Battle disc, 1P with NPC rivals), with AUTO (`PILOT` / `CPU`) driving your car against the NPC rivals.

### Planned
- **Fura DLC Kit** (`v1.3.4`): Rust creator tools for `.F3DLC` packs. Design and the "tools, not a full editor" decision: `docs/features/DLC_KIT.md`.

### Build Speedups
- **Switch:** `build.py switch` runs `make -j<cpus>` (header-touch rebuild 28 s → 14 s).
- **Desktop:** `build.py exe` tracks real header dependencies (`-MMD` `.d` files), so touching a header rebuilds only the files that include it.
- **Android:** `build_apk.py` compiles one object per source in parallel and reuses unchanged ones (17 s → 7 s cold, 2 s with nothing changed).
- Added [`docs/dev/OPTIMIZATION.md`](docs/dev/OPTIMIZATION.md).

### Android 32-bit & Android TV
- New **32-bit APK** (`armeabi-v7a`): `build.py android --abi armv7` builds `Fura3DXPlus-armv7.apk`, and `--abi all` builds both. It is GLES only, and its physics is built without NEON vectorization so it stays arcade-exact.
- **Android TV:** leanback launcher entry plus a generated 320×180 banner. The remote OK / Menu buttons map to A / START. Touch controls are hidden on devices without a touchscreen. Touchscreen and gamepad are optional features.
- **Low-end GPUs:** the GLES backend falls back from OpenGL ES 3 to **ES 2** (with or without MSAA). The VAO lookup accepts the OES extension or ES 3 core.
- `vkgl.c`: fixed 64-bit Vulkan handle truncation in the deferred-destroy list on 32-bit builds.

### Custom Map Physics (Experimental)
- **NATIVE custom-map physics** (new default, **OPTIONS > GAMEPLAY > CUSTOM MAP PHYSICS**, Full only). The arcade's own `CMachine` now drives on DLC maps. The few course functions it calls are answered from the map's `WCL2` mesh: the wheels' ground, the wall hits, the road steering assist, the road-side push, the reverse limit and the course tracker. Everything else is the arcade's: grip, drift, wall bounce and scrape, sparks, tyre marks, smoke and sound. CLASSIC keeps the v1.3.0 projected drive.
  - How it works: a build-time generated `src/phys/rc_fn.h` (`tools/recomp/mkrcfn.py`) plus an `RC_ENTRY` hook in `rc_runtime.h`. It costs nothing in the functions that aren't overridden, and the generated `phys_rc.c` is untouched.
- **Sensible hitboxes:** kerbs, medians and stair risers (anything up to 35 cm) are climbed, not hit. Faces flush with or buried under the floor are ignored. Ledges and buildings are walls, and the car scrapes round building corners instead of wedging into them.
- **No more hops on small bumps:** a wheel's vertical speed comes from the slope under it, not from height jumps. A wheel only leaves the ground when the ground drops away faster than it could fall. Downhills stay planted, and ramps still launch.
- **Rigid chassis:** the four wheels are held to one car. It twists at most 60 cm, rolls at most 35° and pitches at most 30°. A lone wheel up a ramp's edge slips off, a wheel over a drop hangs, and a wheel pushed under a ramp's slope climbs onto it.
  - In the air the car keeps one attitude.
  - Fixes a test map's tall jump ramps: the car tilted to 65°, stalled, then drove on rolled over, and nosed down in jumps.
  - A ramp's side no longer stops a car head-on.
  - A reset onto a ramp no longer drops the front wheels through it.
- **Exhaust fire on custom maps:** the backfire used the previous race's car (two pipes on a one-pipe car). It is now set up after the map's car is known.
- **Tyre marks and smoke** follow the car in CLASSIC mode too.
- Sandbox pack: new **Kerbs & Stairs** (15 cm kerb, 25 cm median, 8 steps up to a 1.44 m platform and down) and **Ledge (60 cm wall)** test areas, each with its own spawn.
- Test hooks: `MT3DX_FR_MAP`, `MT3DX_CMAP_AT`, `MT3DX_CMAP_LOG`, `MT3DX_CMAP_HITLOG`, `MT3DX_CMAP_STEER`, `MT3DX_CMAP_CLASSIC` (see [`docs/TESTING.md`](docs/TESTING.md)).
- **Build:** `build.py switch` removes a Switch `phys_rc.o` that is older than `phys_rc.c`, `rc_runtime.h` or `rc_fn.h`. A build folder that had lost its `.d` files would otherwise ship stale physics.

### Open Roam
- **Open Roam is now fully free roaming** on the stock cities, and no longer just FREE DRIVE with the junction boards removed. FREE DRIVE keeps the arcade's rules: a time attack without a limit.
  - **No reverse limit:** turn round and drive the course backwards as far as you like. The arcade held a car a few tens of metres behind the furthest point it had reached: it stopped dead with its wheels spinning.
  - **No route signs** over the car (and no chime): they pointed the wrong way once the car turned round.
  - **TRAFFIC: ON / OFF** pill on Open Roam's area select, next to DLC MAPS (VIEW, or a tap). OFF empties the traffic generator and hides the oncoming lane's cars. Saved with the options. Stock cities only: DLC maps have no traffic yet.
- The lab's FREE DRIVE no longer inherits Open Roam's rules from an earlier run.

### Switch
- **Big DLC maps no longer crash on load** (a ~400 MB test map): `dkgl` now always batches the texture-upload barriers (thousands of full GPU drains hung the GPU), and custom maps stream in 4 MB a frame, so you can drive while the map fills in.
- `dkgl`: optional **lean barriers** (an empty `lean_barriers.txt` next to the `.nro`) now only narrows the per-frame copy barriers. Off by default until it has been A/B tested on hardware.

---

## v1.3.1 (2026-12-18)

### Fura3DXPlus Lite & Setup GUI
- **Fura3DXPlus Lite (`-DFURA_LITE`, `build.py --lite`, `setup.py --edition lite`):** 100% vanilla Super3DX+ `v1.2.3` build from the same tree, keeping every platform, graphics and netcode fix while compiling out Lab, Open Free Roam / custom maps, DLC & custom BGM, split-screen / AI and custom cameras (`ai.c`, `dlc.c`, `collide.c` excluded; inline stubs in `ai.h`, `dlc.h`, `collide.h`). Installs side-by-side with Full: `output/lite/`, `Fura3DXPlusLite` binaries, Switch Title ID `0100F4A03D000001` (`sdmc:/switch/Fura3DXPlusLite/`), Android `com.furahan.fura3dxplus.lite`. Reuses Full's cached `phys_rc.o`.
- **Cross-platform Rust Setup GUI (`tools/setup_gui/`, `eframe`/`egui`):** one-click data conversion and Full/Lite platform builds with progress (`FURA_GUI` step markers in `setup.py`); `setup.sh` / `setup.bat` open it when built (`--cli` keeps the text menu).
- Added [`docs/features/EDITIONS.md`](docs/features/EDITIONS.md).

### Touch
- **Native Switch touch on `deko3d` (`platform/switch/main_switch.c`):** multi-finger libnx touchscreen polling with per-finger ids.
- **Touch parity audit (`src/menu.c`):** tapping a focused option row's label toggles/steps it, larger chip hitboxes, DLC Manager scroll buttons + `DEL` pills + confirm banner, `DLC MAPS` carousel chevrons, left/right keys only on screens that draw them, bottom-bar Cancel glyph acts as BACK, INFORMATION closes on tap.

### Nintendo Switch Fixes
- **White textures / white UI (`platform/switch/dkgl.c`):** `MAX_TEX` 2048 → 16384 and larger buffer/VAO/slab pools, deduplicated sampler descriptors (256), barriers + cache invalidation after copies/blits/mipmaps, and deleted texture ids retired for a frame before reuse.
- **Missing HUD route indicator:** `glGetIntegerv(GL_CURRENT_PROGRAM)` and blend/depth state now answered on `deko3d`; phantom turn-sign chimes muted on custom free-roam maps (`src/app.c`).

### Menus
- Play-hub discs, headlines and the `NEW RACE` pause word are embedded in the binary (`src/fura_discs_bin.h`, `tools/pack_fura_discs.py --gen-header`) as fallback for older `menu_extra.bin` files (Full only).

---

## v1.3.0 (2026-12-15)

### Open Free Roam & Custom `.F3DLC` Open-World Maps
- **Unchained Stock City Free Roam (`src/car.c`, `src/menu.c`):** Added `OPEN ROAM` / `DLC MAPS` entry from Free Drive (`MENU_VS_AREA`), stripping route-pick barriers and wrong-way reversal blocks, removing the rolling countdown for instant driving, and adding smooth gradual standstill reverse (`0 → 15 km/h` backwards while holding Brake).
- **Custom `.F3DLC` Open-World Maps on Authentic `phys_rc.c` Physics (`src/car.c`, `src/collide.c`, `src/app.c`):**
  - Added `WCL2` memory-mapped 2D spatial-hash triangle collision (`src/collide.h`, `src/collide.c`) with overpass-safe downward ground probes (`col_ground_ex`), curb-clearing capsule wall pushout (`col_wall_push`), and surface material flags (`COL_SURF_*`).
  - Runs 100% original arcade `CMachine` (`phys_rc.c`) car handling on an infinite virtual straightaway, projecting rigid-body linear momentum (`0xab0..0xab8`) directly onto `WCL2` ground/ramps/walls with 4-substep integration, 4-wheel seam bridging, ramp-lip launches, drift-free recenters, and smoothed camera/height tracking — zero teleports or speed spikes.
  - Enabled two-sided custom world rendering (`G.fr_track.two_sided = 1`), optional custom minimap radar (`minimap.png` + `minimap_bounds`), and automatic kill-plane respawn.
- **Arcade `DLC MAPS` Card Carousel & Filterable `DLC MANAGER` (`src/menu.c`, `src/dlc.c`):**
  - Added horizontal arcade card selector (`MENU_FREEROAM`) displaying all enabled `.F3DLC` open-world maps with thumbnails (`"DLC"` fallback), spawn selector, Day/Night toggle, and `STOCK MAPS` switch.
  - Upgraded `MENU_DLC` with clickable filter tabs (`ALL`, `BGM`, `MAPS`, `COURSES`), pack metadata previews, and `LIVE RELOAD DLC PACKS`.
- **Map Authoring Tools (`tools/`):** Added [`tools/pack_custom_map.py`](tools/pack_custom_map.py) (`.obj`/`.glb`/`.gltf` → `.F3DLC` with automatic ground/wall `WCL2` collision + built-in `--sandbox` generator) and [`tools/blender_export_f3map.py`](tools/blender_export_f3map.py).
- Added [`docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md).

---

## v1.2.1 (2026-12-15)

### Split-Screen Audio & HUD Fixes
- **Per-player split-screen audio (`src/sound.c`, `src/app.c`):** Every player seat in 2P–4P Local Split-Screen now renders independent engine synthesis, gear-shift cues, turbo blow-off, and stereo-panned FX (clashing turn-sign chimes are muted in split-screen).
- **Per-slot HUD blink timer isolation (`src/hud.c`):** Indexed `sign_shown[4]`, `sign_t[4]`, and `mark_state[4][4]` by `meter_slot_cur & 3` so hairpin/caution signs and rival markers blink at authentic 1× arcade speed instead of `2×–4×` faster in split-screen.

### DLC Format Rename
- Renamed the DLC archive format from `.fura-dlc` to **`.F3DLC`** across the scanner (`src/dlc.c`), in-game DLC Manager (`src/menu.c`), desktop file pickers (`platform/sdl2/main_sdl.c`), and documentation.

---

## v1.2.0 (2026-12-14)

### Experimental Lab
- Added sandboxed **Experimental Lab** (`MENU_LAB`, Play hub 3rd disc `EX_DISC + 23` + headline `EX_TITLE + 38` via `tools/pack_fura_discs.py`) supporting Local Split-Screen, 1P vs AI (`NPC VERSUS`), Time Attack, and Free Drive (Story Mode excluded; `records_save()` and `garage_save()` strictly blocked during Lab sessions).
- Added 6 one-click presets (`MICRO RC`, `GIANT CARS`, `NO PENALTY`, `HYPER SPEED`, `ICE DRIFT`, `SLOW-MO CHAOS`) and sliders for **Player Car Size** (`35%–225%`), **Rival/Traffic Size**, **Camera Scale** (`SCALE WITH CAR` vs `FIXED (NORMAL)` RC/Giant look), **Speed Penalty** (`NORMAL` / `REDUCED` / `NONE` / `BOUNCE BOOST` along horizontal wall tangent with zero vertical lift), **Power/Top Speed**, **Tire Grip**, **Turning** (`50% Heavy` to `225% Monster` via `CEulerGeoAngle` `0x7a4`), **Game Speed**, and **Traffic** toggle.
- Scaled player/rival/traffic shadows and `CHitDriver` collision hitboxes (pre-allocated `64 × 0x48` pool, capped at `1.55×`, with turn-wall anti-fly & `NaN`/`Inf` recovery guard), plus exhaust backfire, tire marks, headlight pools/flares, tail trails, neon, and oncoming lamps proportionally with car size.
- Added [`docs/features/EXPERIMENTAL_LAB.md`](docs/features/EXPERIMENTAL_LAB.md).

---

## v1.1.1 (2026-12-14)

### Experimental Camera Modes & Stationary Cinematic Cam
- Added **Mounted Cam** (`CAR_VIEW_NOHESI`, rigid rear-boom GoPro/360-style wide FOV), **Drift Cam** (`CAR_VIEW_DRIFT`, velocity-locked corner-exit framing), and **Drone Cam** (`CAR_VIEW_DRONE`, 3D world-space FPV spring flight with horizon banking).
- Added **Stationary Cinematic Cam** (`B` on keyboard, `SELECT`/`-` on controllers, or auto-activates after 6 s idling stopped) cycling 4 HUD-free showcase angles across PC, Switch, and Android.

---

## v1.1.0 (2026-12-14)

### Nintendo Switch Native `deko3d` Backend (`dkgl`)
- **Promoted `deko3d` (`dkgl`) to the default Nintendo Switch graphics backend** (`USE_DEKO3D ?= 1`, with `--mesa` compile-time developer fallback).
- Precompiled all **51/51** `.dksh` Maxwell GPU shaders via devkitPro `uam` (`tools/vkglsl.py dksh`), reducing NRO size by ~5 MB (omitting `switch-mesa`).
- **Real Switch hardware benchmarks (720p):**
  - **1P C1:** `1.72 ms` draw time (**7.7× faster** than Mesa's `13.20 ms`), locked `60.0 FPS` (`59.7 FPS` 1% low, 0 hitches).
  - **4P Split-Screen (Wangan):** `5.93–6.34 ms` draw time, **locked `60.0 FPS`** (`59.8 FPS` 1% low) vs Mesa's `30–42.5 FPS`.
- Added a **2-frame deferred coalescing free-list allocator** for image and buffer slabs (`platform/switch/dkgl.c`) so Story Mode course/time-of-day switches and long multi-race sessions reclaim VRAM cleanly without hitting slab limits.
- Fixed RGB565 R/B hardware swizzle, color renderbuffer attachments, mid-frame ring flush draw-state loss, and offscreen RGBA8 blur targets on `deko3d`.
- Added standalone Switch benchmark/debug client (`Fura3DXPlus-debug.nro`, distinct Title ID `0100F4A03D00DB00`, 180°-flipped icon) and `tools/compare_switch_perf.py`.

### Custom Camera Modes & Global Camera Distance
- Added **Dynamic Chase Cam** (`CAR_VIEW_CHASE`) with velocity-trailing critically-damped spring physics and **`CHASE CAM FEEL`** (`TIGHT` / `BALANCED` / `LOOSE`).
- Added experimental Need for Speed–style **Action Cam** (`CAR_VIEW_ACTION`) with low aggressive stance, acceleration/speed pullback + FOV kick, lateral cornering swing, subtle Dutch-angle horizon roll (`±4.4°`), and high-speed micro-rumble.
- Added **Hood Cam** (`CAR_VIEW_HOOD`) with the full arcade rearview mirror (`GetInfoCarMirror`) and automatic per-car 3D mesh height adaptation (`sync_hood_bounds()`) so tall cab-over vans like the **HIACE** mount cleanly above the roof brow without clipping.
- Added global **`CAMERA DISTANCE`** (`NEAR (ARCADE)` / `MEDIUM` / `FAR` / `HIGH`) applying to **Original Arcade Chase**, **Dynamic Chase**, and **Action Cam**, plus keyboard **`V`** to cycle distance live in-race with a toast.
- Fixed 4P split-screen car/shadow visibility across all new camera modes.

### Cross-Platform DLC System & Multi-Format Custom BGM
- Added **DLC Manager** (`OPTIONS → DLC MANAGER`, `src/dlc.h` / `src/dlc.c`) supporting auto-extracted ZIP archives (`zlib`, initially `.fura-dlc`, renamed `.F3DLC` in `v1.2.1`) and unpacked pack folders (`manifest.json`), with persistent ON/OFF toggling (`dlc_state.cfg`) and double-confirm uninstall.
- Added native **PC DLC File Picker** (`zenity`/`kdialog` on Linux, `GetOpenFileNameA` on Windows, `osascript` on macOS; cleanly hidden on Switch).
- Added **`CUSTOM MUSIC`** (`bgm/` folder) and **multi-track DLC Music Packs** directly into **`Meter & BGM` → `BGM sound source`** (`MENU_CARDSET`) with horizontal `<` / `>` scrolling and arcade-identical **`VIEW CHANGE`** track cycling (`RANDOM` → exact tracks with live preview → `NO BGM`) across Time Attack, Story, and Free Drive.
- Added native zero-dependency **`.flac`** (`dr_flac`), **`.mp3`** (`dr_mp3`), and **`.wav`** decoding alongside **`.ogg`** (`stb_vorbis`) on **Nintendo Switch, Android, and PC**, plus **`ffmpeg` pipe decoding** for `.m4a`/`.aac`/`.opus`/`.wma` on desktop PC.
- Persisted selected BGM sound source by stable pack ID (`cbgmid`) and last track (`lastbgm`) across reboots, falling back cleanly if a pack/file is removed.

### Android & Setup Fixes
- Fixed Android Vulkan (`vkgl.c`) car paint reflection static flashes by guarding illegal scaled `vkCmdResolveImage` blits and clearing newly created `senv`/`blur` FBOs.
- Fixed `setup.sh` / `setup.bat` / `setup.py` venv reuse, Android `--no-embed` detection, and interactive platform prompts.
- Added [`ROADMAP.md`](docs/fura/ROADMAP.md), [`docs/platforms/DEKO3D_SWITCH.md`](docs/platforms/DEKO3D_SWITCH.md), and camera/DLC/BGM docs.

---

## v1.0.0

- **Synced with Upstream Super3DX+ v1.2.3 (`8172c69`):** Async pipe-threaded log writer, smooth roof/bumper view with preserved 60 Hz shake, VPN LAN broadcast/reply, per-car aero paint in Versus fly-in, double-Esc / Android Back quit confirmation, right-click BACK, `SPEED CAMERA FLASH`, Free Drive lobby distance restore, Outrun `TOTAL TIME` + Yuuji's white R33 + whole JP cut-in lines, Story Ch. 14 ending accuracy, Gemballa Export support, `NEON GLOW`, 4 extra Time Attack courses, and `VS_BUILD 174`.
- **Nintendo Switch Port (`platform/switch/`):** Dedicated Horizon OS frontend (`Fura3DXPlus.nro`, Title ID `0100F4A03D000000`), 8 MB main-thread stack, `clkrst` DVFS boost, native HD Rumble, `hidLaShowControllerSupport` controller pairing, `sdmc:/switch/Fura3DXPlus/` isolation, and safe `.tmp` save recovery.
- **2P–4P Local Split-Screen & Tactical AI (`NPC VERSUS` + CPU Seats):** Independent per-player car/tuning/HUD viewports, 3–50 km races, always-available 1P pause, and Story-NPC-caliber AI with traffic-gap planning and stuck recovery.
- **Android Tabletop & Multi-Pad Support (`platform/android/`):** 16-finger touch Tabletop 2P/3P/4P split-screen, 4 simultaneous Bluetooth/USB gamepads, native Android keyboard dialog for Online Versus, and `arm64-v8a` Vulkan APK builder.
- **Switch `zerotier-nx` Dual-Socket Hosting & Cross-Platform Versus (`src/net.c`, `src/vs_host.c`):** Native `ztnx:ctl` IPC + dual-socket hosting on Switch, `<save>/lan_peers.txt` unicast discovery, and `yt::CBranch` Versus route-pick junction deadlock fix.
- **Unified Setup & Shared Data Layout (`setup.sh`, `setup.bat`, `setup.py`):** Single shared `output/data/` reused across Linux, Windows, macOS, Switch, and Android builds.
