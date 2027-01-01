/* Platform-independent game loop; main.m forwards lifecycle, touches and frames. */
#ifndef APP_H
#define APP_H

/* data_dir holds c1.wpk, c1.wcl and fd3s.wpk. Returns 0 on success. */
/* Before app_init: a writable folder for the player's files (records, garage, the last time
 * zone, perf.log) when data_dir is read-only, as the app bundle of an .ipa install. */
void app_save_dir(const char *dir);
void app_gpu_lost(void); /* the GPU was lost (Android): remembered, so that the next start keeps the 3D at one size (app.c) */
/* Before app_init on a screen wider than 4:3 (an iPhone's 3:2): the 1024x768 layout in its
 * middle, edge layout px more on each side; the race's touch keys key_k times as big. It also
 * turns on the iPhone's cuts. Touches then come in the layout's px (x from -edge). */
void app_wide(float edge, float key_k);
/* Before app_wide on a fast device (Android): no iPhone cuts though the screen is wide, the
 * maps drawn further. */
void app_console(void);
/* A desktop window's size: before app_init and again whenever the window changes (between frames). The framebuffer is that size;
 * a window wider than 4:3 is app_wide's screen (the layout in its middle, the sides filled), one taller than 4:3 must be given
 * as the 4:3 part the game draws in (the platform keeps it at the window's bottom). */
void app_resize(int fb_width, int fb_height);
int app_init(const char *data_dir, int fb_width, int fb_height, float screen_w, float screen_h);
void app_touch(void *id, int phase, float x, float y);
void app_frame(float dt);
/* The platform's quit key (Esc on a desktop, the system back key on Android; key: its name on the notice): the first press shows "PRESS <key>
 * AGAIN TO QUIT" for two seconds, and only a second press inside them says yes (1). Issue 101: one Esc closed the game with no warning. */
int app_quit_request(const char *key);
/* that notice, for the platform to draw over an attract movie it shows (app_movie() >= 0: app_frame leaves it out then) */
void app_quit_overlay(void);
/* A phone's back key (key: its name on the notice): the menus' BACK, one screen a press; the race's pause; on the starting page (the title and its
 * attract loop) the quit above. 1: leave the app now, 2: the first press there (the notice is up), 0: taken by the game. On the game's thread. */
int app_back_key(const char *key);
/* Keys of a keyboard or a pad's buttons, for the race (the menus take touches: the platform moves a cursor and taps). */
enum { APP_KEY_LEFT, APP_KEY_RIGHT, APP_KEY_ACCEL, APP_KEY_BRAKE, APP_KEY_SHIFT_UP, APP_KEY_SHIFT_DOWN,
       APP_KEY_CAMERA, APP_KEY_RESET, APP_KEY_TRANS, APP_KEY_PAUSE,
       APP_KEY_GEAR_1, APP_KEY_GEAR_2, APP_KEY_GEAR_3, APP_KEY_GEAR_4, APP_KEY_GEAR_5, APP_KEY_GEAR_6 /* an H shifter's positions */,
       APP_KEY_FLASH /* held: the headlights flash (a versus race) */ };
/* down: pressed (1) or let go (0). The one-press keys (shifts, camera, reset, transmission, pause) act on the press. */
void app_key(int key, int down);
/* A control of the menus (menu.h's MENU_ACT_*): the steering, the shifter, the gas, the brake, the view button, from a keyboard
 * or a pad (docs/INPUT.md). Taken wherever a menu, the pause menu or a result is up; the race itself takes app_key. */
void app_menu_action(int act);
/* A keyboard key or pad button pressed or let go (bind.h: kind BIND_KEY with the platform's keycode, BIND_PAD with a BP_* code; repeat: the
 * key repeat of a held one): the bindings turn it into the race's action (app_key) or the menus' (app_menu_action). */
void app_input(int kind, int code, int down, int repeat);
/* A pad axis moved (bind.h AXIS_*; v -1..1, a trigger 0..1): the steering, the gas and the brake take theirs through the bindings. */
void app_axis(int axis, float v);
/* Local split-screen multiplayer: per-player input, axis, rumble, and P1 input mode. */
enum { APP_P1_KB_PAD = 0, APP_P1_KB_ONLY = 1, APP_P1_PAD_ONLY = 2 };
void app_input_p(int player, int kind, int code, int down, int repeat);
void app_axis_p(int player, int axis, float v);
void app_rumble_p(int player, float *low, float *high);
int app_p1_input_mode(void);
int app_local_split(void); /* a local mode with a view for each player: touch keys are each view's own matter */
int app_local_active(void);
void app_set_pad_info(int slot, const char *name);
/* whose names the pad's buttons have on the screen (an Xbox pad's until told): two Joy-Cons or a Pro Controller, a left or a right Joy-Con held sideways */
enum { APP_PAD_XBOX, APP_PAD_SWITCH, APP_PAD_JOYCON_L, APP_PAD_JOYCON_R };
void app_pad_kind(int kind);
/* Platform capability adaptation: console/handheld platforms without a keyboard call app_pad_only(1)
 * so Local Multi locks P1 to Pad 1 and hides the PC keyboard toggle. Platforms with a native OS
 * controller pairing UI (e.g. Nintendo Switch) call app_pad_pair_row(1) and poll app_pad_pair_req(). */
void app_pad_only(int on);
void app_tabletop_default(int on);
void app_pad_pair_row(int on);
int app_pad_pair_req(int *min_players, int *max_players);
/* Native OS software keyboard hook for ONLINE VERSUS address/hostname/room-code input (e.g. Switch swkbd),
 * plus desktop direct typing/clipboard paste helpers. */
void app_vs_kbd_row(int on);
int app_vs_kbd_req(char *initial, int cap);
void app_vs_set_addr(const char *addr);
/* The input readout (steering, gas and brake bars, the raw axes) over the race: on, off or (-1) switched. */
void app_readout(int on);
void app_phys(int on); /* the physics panel on, off or (-1) flipped (F4) */
void app_tune(int on); /* the steering filter's tuning panel on, off or (-1) flipped (F5) */
/* The binding screen is waiting for an input: the platform gives it the escape key too, not its own meaning. */
int app_bind_capturing(void);
/* The race is on screen and takes the keys (not a menu, the pause menu or a result). */
int app_racing(void);
int app_panel_open(void); /* the steering filter (F5) or physics (F4) panel is over the race */
/* the window mode (the PC player): 0 windowed, 1 fullscreen; app_window_row(1) gives the game options their WINDOW MODE row */
int app_fullscreen(void);
void app_set_fullscreen(int on);
void app_toggle_fullscreen(void);
void app_window_row(int on);
/* the PC player's ASPECT RATIO (menu.h MENU_ASPECT_*): FREE, the window's own shape; 4:3 or 16:9, the picture that shape in the window's middle, black bars
 * round it. app_aspect_row(1) gives the display options the row; app_aspect is the choice now */
void app_aspect_row(int on);
int app_aspect(void);
/* the touch keys out in the black bars beside the picture (hud.h hud_key_edge): before app_resize; app_bar_keys draws them there (scissored to the bars) */
void app_key_edge(float edge);
void app_bar_keys(void);
/* the macOS player's BACKGROUND LOADING: app_loader_row(1) gives the graphics options its row; app_loader_pref reads the saved choice (1 on) from a save folder, before the game starts */
void app_loader_row(int on);
int app_loader_pref(const char *dir);
/* the Windows player's DEBUG OPTIONS rows: app_pc_row(1) gives them; app_pc_pref reads the saved GRAPHICS API, FRAME PACING and FRAME TIMING LOG
 * (menu.h MENU_PC_API_*, MENU_PC_PACE_*, 0/1) from a save folder before the game starts; the pacing and the log apply at once (app_pc_pace, app_pc_log) */
void app_pc_row(int on);
void app_pc_api_set(int api); /* the GRAPHICS API set and saved (the player's fallback to D3D11 after a crash on Vulkan) */
void app_pc_pref(const char *dir, int out[3]);
int app_pc_pace(void);
int app_pc_log(void);
/* DISPLAY's VSYNC off (1), FPS LIMIT (frames a second, 0 none) and AUDIO LATENCY (frames a sound buffer; read when the sound opens) */
int app_vsync_off(void);
int app_fps_cap(void);
int app_audio_frames(void);
/* the versus protocol (VS_BUILD): the build the online servers let in or turn away */
int app_vs_build(void);
/* the Windows player's network options rows (ALLOW THROUGH FIREWALL, OPEN LOG FOLDER): app_firewall_row(1) gives the screen them */
void app_firewall_row(int on);
/* 1 while the race on screen is drawn with smooth motion (the picture blended between the physics' steps: a display that is not 60 Hz, a versus): the
 * platform should then show a frame every refresh of the display, not hold itself to 60 a second. */
int app_smooth(void);
int app_unsmooth_race(void);
/* The screen's refresh in Hz where the platform knows it (the PC player, which shows its menus at 60 on a faster screen): smooth motion is chosen by it */
void app_display_hz(float hz);
/* 1: smooth motion in every race whatever the option says (the player cannot show the game at 60 on this screen) */
void app_force_smooth(int on);
/* Android's 60 FPS LOCK (graphics screen): app_frame_lock_row(1) gives it the row; app_frame_lock() is 1 while it is on, the platform's to ask the system for a 60 Hz screen */
void app_frame_lock_row(int on);
/* Android's SCREEN RESOLUTION (DISPLAY, issue 127): app_out_row(1) gives it the row; app_out_pct() the share of the panel the window's buffers are, 100 its own */
void app_out_row(int on);
int app_out_pct(void);
int app_frame_lock(void);
/* the refresh rate (Hz) the Android player asks the system to run the screen at for its window: 60 (the lock), 120 (smooth motion on), 0 (left to the system) */
int app_frame_pref(void);
/* the network options screen: the action it asks of the platform, once (1 allow through the firewall, 2 open the log folder, 3 the diagnostics text to the clipboard), and that text */
int app_net_act(void); /* (4: app_clip_text to the clipboard; 5: the clipboard's text to app_paste) */
const char *app_net_diag(void);
const char *app_clip_text(void);
void app_paste(const char *text);
/* the platform has a clipboard (the online screens' COPY and paste) */
void app_clipboard_row(int on);
/* a right click (1024 x 768): 1 taken (a paste on the join screen's field), 0 the menus' back */
int app_right_click(float x, float y);
/* the right button's press, drag and let go (TOUCH_*), and the mouse wheel's notches (up +) with the pointer at x, y: the car viewer's and MODS' (EXTRAS) */
void app_mouse_right(int phase, float x, float y);
void app_mouse_wheel(float v, float x, float y);
/* the save folder (the log's) */
const char *app_save_folder(void);
/* the save data screen's exports folder (net_act 7 opens it) */
const char *app_exports_folder(void);
/* the platform's part of SAVE DATA (Android): an export copied where the player sees it (Downloads), and the system's file picker for an import (many: for
 * more than one file), which copies the file into the folder; then app_savedata_picked with its name ("" none picked): 0 not now, again next frame */
void app_savedata_hooks(void (*copy_out)(const char *path), void (*pick)(const char *dir, int many));
int app_savedata_picked(const char *name);
/* Android without the data in the apk: SAVE DATA offers IMPORT GAME DATA (the game starts again and asks for the zip) */
void app_data_import_offer(void);
/* Android's own keyboard for a text of MODS: it is shown with a title and the text to start with, takes at most max letters, and calls app_text_typed
 * with what was typed (any thread; NULL cancelled). A PC's: what is typed or pasted meanwhile, UTF-8 (NULL: nothing); 1 while a text is being typed */
void app_text_hook(void (*ask)(const char *title, const char *text, int max));
void app_text_typed(const char *text);
int app_text_put(const char *text);
/* MODS: a file it wants chosen (its kinds, "*.f3mod *.png", once a request; NULL none), the one chosen or why there is none (NULL, NULL: cancelled),
 * and one dropped on the window. pack: a music pack's id when it is songs, as many as the player likes, each of them given to app_file_song */
const char *app_file_pick(const char **pack);
void app_file_list(int on); /* 1: no window for files here (the Switch): MODS shows the files of mods/files itself. MT3DX_FILE_LIST=1 for a test */
void app_file_song(const char *pack, const char *path);
/* MODS' liveries: a car model's file, its page as this paint has it (a texture, 0 not read yet), and how high it stands (0 not read yet) */
const char *app_car_file(int pack);
void app_car_packs_free(void); /* the car packs' models out of GL and their files closed (before the packs' files change) */
const char *app_livery_car(int pack); /* the name a car model's liveries are kept under, NULL when it takes none */
int app_livery_kit(int pack, int aero); /* 1 a body kit whose page has another layout than its car's: no livery on it */
unsigned app_paint_page(int pack, int paint);
float app_car_tall(int pack);
void app_file_picked(const char *path, const char *error);
void app_file_dropped(const char *path);
/* the BLACK LEVEL option (0 off .. 10): the PC player pulls the picture's blacks down by it (a display or driver that lifts them) */
int app_black_level(void);
/* the controller rumble now, 0..1 each: the heavy motor and the light (zero outside a running race; haptic.h) */
void app_rumble(float *low, float *high);
/* the steering wheel's forces now (ffb.h; the platform plays them on the chosen device; zero outside a running race, the test's anywhere) */
struct ffb_out_s;
void app_ffb(struct ffb_out_s *out);
float app_speed_kmh(void); /* the player's car's speed, signed */
/* The iPad's turn about the screen's normal from level (radians, clockwise as the player
 * sees it positive), for steering by tilt (the OPTION screen's GYRO); main.m each frame. */
void app_tilt(float radians);
/* Steering by tilt is on (main.m reads the gravity only then). */
int app_wants_tilt(void);
/* The start button (a tap on the attract movie): leaves the attract loop if it is up. */
void app_press_start(void);
/* The menu screen now (menu.h's MENU_* in order), -1 in a race: for logs and tests. */
int app_screen(void);
/* EXIT on the main menu: the player closes (the console it runs on, started by systemd, shuts down) */
int app_exit_requested(void);
int app_exit_for_import(void); /* (the close is SAVE DATA's, for an import: no power-off on the Pi) */
/* the card's token for the online server in use (src/cardkey.h): the key made and saved the first time; 0 none */
int app_card_token(int card, char out[65]);
/* the app's end: a versus game (or race) it is in is left, the others told */
void app_vs_leave(void);
/* The attract movie to show now (0 atruct, 1 playdemo, 2 tutorial; see main.m), or -1. */
int app_movie(void);
/* The movie shown for app_movie() ended, or its file is missing. */
void app_movie_done(void);
/* The menu or race BGM that should play: a file name in data_dir/sound/bgm (without
 * .m4a), or NULL for none (the attract loop has its own sound). */
const char *app_bgm(void);
/* The track to queue after the one playing (the 10-in-a-row's next loop), NULL for none: bgm_next */
const char *app_bgm_next(void);
/* the BGM's level over its own (1; the story ending's fade out): the platform code (platform/ folders) */
float app_bgm_level(void);
/* how long a track just started comes up over, in seconds (the desktop player's bgm_fade_in; Android's start at full) */
float app_bgm_fade(void);
/* Loading on a thread of its own, so the menus keep their frames: after app_init main.m
 * runs app_loader on a new thread with a GL context sharing the app's current there; it
 * never returns. Without it the menu frames load in their spare time. */
void app_loader(void);
/* main.m after each frame's presentRenderbuffer, with the time it waited there: the loading
 * thread runs till the next frame (app_loader) */
void app_frame_done(double present_ms);
/* The app goes to the background (1) or comes back (0): the loading thread stops while it
 * is away, where iOS allows no GL. */
void app_suspend(int away);
/* iOS is short of memory: free what can be loaded again. */
void app_memory_warning(void);
const char *app_error(void);

/* The benchmark (docs/features/BENCHMARK.md; no-ops in Lite). The Switch's debug build: every race recorded, or (auto_run) the benchmark at once, this many
 * seconds a scene (0: all of it), then the game closes; its files at the end. app_share_hook: hands a text to another app (Android's share sheet). */
void app_bench_enable(const char *backend, int auto_run, float seconds);
void app_bench_flush(void);
void app_share_hook(void (*share)(const char *text));

/* Cross-platform DLC file picker capability (enabled on desktop PC; omitted on Switch). */
void app_dlc_pick_row(int on);
int app_dlc_pick_req(void);
void app_dlc_import_path(const char *path, int more); /* a pack to import, and how many come after it ("": one that could not be read) */
int app_dlc_importing(void);                          /* 1 while one given is not in yet: its file must stay */
void app_busy_hook(int (*begin)(int r[4]), void (*end)(void)); /* pictures while the game is at work for long (packs unpacked): begin makes the screen ready and gives the game's part of it (x, y, w, h; 0: no picture now), end shows it */
void app_dlc_limits(char *s, unsigned long n);               /* the packs and cars there is no place for, behind the DLC Manager's line */

/* Cycle global camera distance (NEAR (ARCADE) / MEDIUM / FAR / HIGH) in-race (default keyboard V). */
void app_cam_dist_cycle(void);

/* Toggle Stationary Cinematic Cam when stopped (keyboard B or gamepad SELECT/-; also auto-triggers on idle). */
void app_cinematic_toggle(void);
/* Free Cam (Full; no-ops in Lite): whether it is up, and the SDL frontend's keys (freecam.h FC_K_*) and mouse (a right drag's pixels, the wheel's notches) */
int app_freecam_active(void);
void app_freecam_key(int k, int down);
void app_freecam_mouse(float dx, float dy, float wheel);

/* Open Free Roam helpers (R: reset to safe road, T: teleport to next spawn, F9: log current coords/yaw). */
void app_freeroam_reset(void);
void app_freeroam_log_coord(void);

#endif
