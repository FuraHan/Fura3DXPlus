#include "app.h"
#include "dlc.h"
#include "track.h"
#include "bind.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>
/* (the NDK's zconf.h defines far and near away, for 16-bit DOS) */
#undef far
#undef near
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#endif
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_time.h>
#else
#include <time.h>
#endif

#include "anm.h"
#include "car.h"
#include "collide.h"
#include "freecam.h"
#ifndef FURA_LITE
#include "showcase.h"
#endif
#include "camhit.h"
#include "capture.h"
#include "pose.h"
#include "replay.h"
#include "cardlc.h"
#include "carwheel.h"
#include "gulldb.h"
#include "partdb.h"
#include "rivaldb.h"
#include "tendb.h"
#include "storycity.h"
#include "storynight.h"
#include "storymovie.h"
#include "storyinfo.h"
#include "gl.h"
#include "haptic.h"
#include "ffb.h"
#include "ghost.h"
#include "tarank.h"
#include "lobby.h"
#include "punch.h"
#include "ghostdb.h"
#include "hud.h"
#include "lights.h"
#include "spark.h"
#include "stagefx.h"
#include "trail.h"
#include "mathx.h"
#include "menu.h"
#include "minicourse.h"
#include "nat.h"
#include "netdiag.h"
#include "net.h"
#include "vs_host.h"
#include "ztnx_ipc.h"
#include "render.h"
#include "sound.h"
#include "title.h"
#include "ai.h"
#ifndef FURA_LITE
#include "bench.h"
#include "testrun.h"
#include <stdarg.h>
#if defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif
#ifdef __APPLE__
#include <sys/sysctl.h>
#endif
#endif
#include "biglobby.h"
#include "http.h"
#include "cardkey.h"
#include "livery.h"
#include "music.h"
#include "savedata.h"

#define MAX_ARROWS 128

/* The arcade's maps by city (car.h CAR_TOKYO..) and time zone (menu_state.zone): Tokyo's
 * morning (other_stage/c1_daytime.lua) and night (tokyo/night/night.lua), packed by
 * tools/pipeline.py (pack_tokyo), the other cities' .lua files in data/<city>/daytime and night by
 * tools/stage/pack_city.py; each with its sky box, junction arrow boards (arrows*.wpk) and
 * street lights (lights*.bin, tools/stage/pack_lights.py) and its minimap (hud_set_city).
 * Only the chosen map is in GL at a time. */
static const char *const CITY_FILE[CAR_CITIES] = { "tokyo", "oosaka", "hakone", "nagoya", "fukuoka" };
/* their FogParam (the global fog: far, near, colour) */
static const struct {
  float far, near, color[3];
} FOG[CAR_CITIES][2] = {
  { { 35000.0f, 100.0f, { 0.6f, 0.75f, 0.8f } }, { 25000.0f, 250.0f, { 0.6f, 0.75f, 0.8f } } },
  { { 25000.0f, 1.0f, { 0.88f, 0.88f, 0.905f } }, { 25000.0f, 250.0f, { 0.3f, 0.3f, 0.3f } } },
  { { 15000.0f, 100.0f, { 0.6f, 0.7f, 0.75f } }, { 2000.0f * 1.8f, 250.0f, { 0.1f, 0.1f, 0.1f } } },
  { { 25000.0f, 1.0f, { 0.88f, 0.88f, 0.905f } }, { 25000.0f, 1.0f, { 0.3f, 0.3f, 0.3f } } },
  { { 16000.0f, 1.0f, { 0.0f, 0.0f, 0.0f } }, { 25000.0f, 1.0f, { 0.3f, 0.3f, 0.3f } } },
};
/* the port's own grade of a map and its sky (render_params.grade; 0 none): Hakone's morning
 * in a brighter, warmer sun, its night darker under a cool moon, the lamps and the cars
 * as they are (one multiply in the scene programs, nothing for the A5X) */
static const float MAP_GRADE[CAR_CITIES][2][3] = {
  [CAR_HAKONE] = { { 1.16f, 1.12f, 1.02f }, { 0.72f, 0.74f, 0.82f } },
};
/* the cars' lights (render_params light_*), data/car_light.lua by course and time zone
 * (clGraphicFrame::initCarLight): the sun and the "headlight", the scene ambient for every
 * car; its material (diffuse 1, ambient 0.9) lights all but the car.cg / car_blend.cg parts */
typedef struct {
  float dir[2][3], diffuse[2], ambient, mat_diffuse, mat_ambient;
  float fill_dir[3], fill, ff_ambient; /* the menus' (MENU_LIGHT) */
} car_light;
static const car_light CAR_LIGHT[CAR_CITIES][2] = {
  { /* tokyo-daytime, tokyo-night */
    { { { -0.5f, -1.0f, -0.3f }, { 0.0f, -1.0f, 0.0f } }, { 0.62f, 0.52f }, 0.35f, 1.0f, 0.9f },
    { { { 0.5f, -0.15f, -0.3f }, { 0.0f, -1.0f, -0.2f } }, { 0.73f, 0.55f }, 0.32f, 1.0f, 0.9f } },
  { /* oosaka */
    { { { -0.5f, -1.0f, -0.3f }, { 0.0f, -1.0f, 0.0f } }, { 0.62f, 0.53f }, 0.35f, 1.0f, 0.9f },
    { { { 0.5f, -0.2f, -0.3f }, { 0.0f, -1.0f, -0.2f } }, { 0.73f, 0.54f }, 0.29f, 1.0f, 0.9f } },
  { /* hakone */
    { { { 0.5f, -1.0f, -0.3f }, { 0.0f, -1.0f, 0.0f } }, { 0.62f, 0.45f }, 0.31f, 1.0f, 0.9f },
    { { { 0.5f, -1.0f, -0.3f }, { 0.0f, -1.0f, 0.0f } }, { 0.79f, 0.66f }, 0.14f, 1.0f, 0.9f } },
  { /* nagoya */
    { { { -0.5f, -1.0f, -0.3f }, { 0.0f, -1.0f, 0.0f } }, { 0.62f, 0.53f }, 0.35f, 1.0f, 0.9f },
    { { { 0.5f, -0.2f, -0.3f }, { 0.0f, -1.0f, -0.2f } }, { 0.73f, 0.54f }, 0.29f, 1.0f, 0.9f } },
  { /* fukuoka */
    { { { -0.5f, -1.0f, -0.3f }, { 0.0f, -1.0f, 0.0f } }, { 0.62f, 0.53f }, 0.35f, 1.0f, 0.9f },
    { { { 0.5f, -0.2f, -0.3f }, { 0.0f, -1.0f, -0.2f } }, { 0.73f, 0.54f }, 0.29f, 1.0f, 0.9f } },
};
/* the menus' (clMenu3dEnvironment(n)): data/menu/menu.lua (0) and menu_<n>.lua. The car programs read the first two lights and the ambient
 * addRender sets (0.1); the fixed-function parts (tyres, interiors) all of them, with GL's default material (0.8, 0.2): the last light, 1.1
 * strong, and the lights' own ambients, summed and times the material's. (Sets 10 to 13, 15 and 16 have one light more, left out.) */
static const car_light MENU_LIGHT[] = {
  { { { -0.3f, -0.7f, -1.0f }, { 1.0f, -0.7f, -0.3f } }, { 0.9f, 0.7f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.21f }, /* 0 */
  { { { -0.4f, -0.3f, -0.9f }, { 0.1f, -0.0f, -0.9f } }, { 0.9f, 1.0f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.22f }, /* 1 */
  { { { -0.9f, -0.8f, -0.3f }, { 1.0f, -1.0f, 0.0f } }, { 0.9f, 0.5f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.21f }, /* 2 */
  { { { 0.2f, -0.2f, -0.9f }, { -0.6f, -0.2f, -0.9f } }, { 0.9f, 0.75f }, 0.1f, 0.8f, 0.2f, { 0.0f, 0.0f, -1.0f }, 1.1f, 0.41f }, /* 3 */
  { { { 1.0f, -0.8f, -0.9f }, { -1.0f, -0.7f, -0.8f } }, { 0.85f, 0.8f }, 0.1f, 0.8f, 0.2f, { 0.0f, 0.0f, -1.0f }, 1.1f, 0.41f }, /* 4 */
  { { { 0.7f, -0.8f, 1.0f }, { -0.3f, -0.2f, 1.0f } }, { 1.0f, 1.0f }, 0.1f, 0.8f, 0.2f, { 0.0f, 0.0f, -1.0f }, 1.1f, 0.51f }, /* 5 */
  { { { 0.8f, -0.7f, -0.8f }, { -0.9f, -0.8f, -0.9f } }, { 0.9f, 0.7f }, 0.1f, 0.8f, 0.2f, { 0.0f, 0.0f, -1.0f }, 1.1f, 0.41f }, /* 6 */
  { { { -0.8f, -0.8f, 1.0f }, { 0.7f, -0.2f, 0.9f } }, { 1.0f, 0.8f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.27f }, /* 7 */
  { { { -0.9f, -0.8f, 0.7f }, { 1.0f, -0.7f, 0.8f } }, { 0.9f, 0.7f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.21f }, /* 8 */
  { { { -0.7f, -0.7f, 0.8f }, { 0.9f, -0.7f, 0.9f } }, { 0.9f, 0.9f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.21f }, /* 9 */
  { { { -0.1f, -1.0f, -0.8f }, { 0.3f, -0.1f, 1.0f } }, { 0.9f, 1.0f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.25f }, /* 10 */
  { { { 0.4f, -0.2f, -1.0f }, { -0.7f, -0.8f, -1.0f } }, { 1.0f, 0.9f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.35f }, /* 11 */
  { { { -0.8f, -0.8f, -1.0f }, { 0.0f, -0.2f, 1.0f } }, { 1.0f, 1.0f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.27f }, /* 12 */
  { { { -0.8f, -0.8f, -1.0f }, { 0.0f, -0.2f, 1.0f } }, { 1.0f, 1.0f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.27f }, /* 13 */
  { { { 0.0f, -1.0f, -1.0f }, { 1.0f, -1.0f, 0.0f } }, { 0.9f, 0.5f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.21f }, /* 14 */
  { { { -0.8f, -0.8f, -1.0f }, { 0.0f, -0.2f, 1.0f } }, { 1.0f, 1.0f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.27f }, /* 15 */
  { { { 0.4f, -0.3f, 1.0f }, { -0.7f, -0.9f, 0.9f } }, { 1.0f, 0.9f }, 0.1f, 0.8f, 0.2f, { 1.0f, 0.0f, -1.0f }, 1.1f, 0.35f }, /* 16 */
};

static const car_light *menu_env_light(int env) {
  return &MENU_LIGHT[env >= 0 && env < (int)(sizeof MENU_LIGHT / sizeof MENU_LIGHT[0]) ? env : 0];
}

static void set_car_light(render_params *rp, const car_light *l, const mat4 *view) {
  for (int k = 0; k < 3; ++k) {
    for (int i = 0; i < 2; ++i) {
      rp->light_dir[i][k] = l->dir[i][k];
      rp->light_diffuse[i][k] = l->diffuse[i];
    }
    rp->ambient[k] = l->ambient;
    rp->material_diffuse[k] = l->mat_diffuse;
    rp->material_ambient[k] = l->mat_ambient;
    rp->fill_dir[k] = l->fill_dir[k];
  }
  rp->ff_fill = l->fill, rp->ff_ambient = l->ff_ambient;
  rp->view = *view;
}

/* clMapDisp::initSkyBox puts the sky box 1000 m down */
#define SKY_DROP 10000.0f

/* car models: the car select's (data/cars, CARDB_PACKS), then the story rivals' own
 * (data/chara, RIVALDB_CHARA), then a slot for each 10-in-a-row character with no story
 * pack (TENDB_CHAR's chara -1: Yuuji's white R33, issue 108), data/chara/<its folder in
 * lower case>.wpk (pack_cars.py --chara), used only when the data has it */
#define TEN_PACK0 (CARDB_NPACKS + RIVALDB_NCHARA)
#define CARDLC_PACK0 (TEN_PACK0 + TENDB_NCHAR) /* the car packs' models (cardlc.h) */
#define NPACKS (CARDLC_PACK0 + CARDLC_MAX)

/* what the menus want loaded, for the loading (load_wants_now) */
typedef struct {
  int order[NPACKS], n; /* car models, most wanted first */
  int first;                  /* how many of them come before the course */
  int cars_before_warm;       /* the rest before warming the course (in the car select) */
  int paints[NPACKS], n_paints; /* car models whose other paints are wanted (the car under the cursor) */
  int paints_first;           /* those come before the course too (in the car select) */
  int hold_track;             /* the last map is still being freed: the next waits */
  int course;                 /* the course chosen: the map warms from its start out (warm_step) */
} load_wants;

/* what is loaded, from the loading to the menus (load_sync) */
typedef struct {
  signed char pack[NPACKS];  /* 1 in GL, -1 missing, 0 not (yet) */
  signed char paint[NPACKS]; /* 1 its other paints are in GL too */
  int track;                       /* 1 all of the map is in GL, 2 and first-drawn (warm_step) */
  int start;                       /* course + 1 whose start the race's first frames find warm (warm_step) */
} load_news;

#define CAR_BEST_MAX 512 /* car types' records kept (47 cars, 6 courses) */
/* the dress-up wheels kept in GL: the change screen's place, those either side, its colours */
#ifdef FURA_LITE
#define WHEEL_SLOTS 8
#define MENU_AERO_SLOTS 6 /* (the car select's page shows five: with 4, a page of five aero cars left its last one undrawn, issue 132) */
#define VINYL_KEEP 5 /* (a versus: up to four cars at once) */
#else /* (a local race's cars, each with parts of its own) */
#define WHEEL_SLOTS (CAR_VERSUS_MAX + 2)
#define MENU_AERO_SLOTS CAR_VERSUS_MAX
#define VINYL_KEEP (CAR_VERSUS_MAX + 1)
#endif
enum { WHEEL_FREE, WHEEL_READY, WHEEL_UP, WHEEL_WARM, WHEEL_MISSING };

static struct {
  wpk_scene track; /* the map of track_city and track_zone */
  int track_city, track_zone;
  int track_in; /* 1 + 2 * the city + the zone of the map in track (a DLC map changes track_zone alone), 0: none */
  int extras_city; /* the city whose sky boxes, arrow boards, lights and minimap are loaded (-1 none) */
  /* render_hq up (Android); the OPTION screen's graphics switches last applied (hq_apply),
   * the maps' ASTC packs (*.astc.wpk) in use */
  int hq_on, hq_bloom, hq_ssao, hq_env, hq_ssao_made, hd_maps, hd_reload;
  wpk_scene track_old; /* the other time zone's, freed a step a menu frame (track_open) */
  wpk_scene sky[2];
  /* the car select's models (data/cars, tools/stage/pack_cars.py), loaded as the menus need
   * them; fd3s.wpk stands in for any that is missing */
  wpk_scene fd3s, packs[NPACKS];
  signed char pack_state[NPACKS]; /* 0 not loaded, 2 going up, 3 first drawing, 1 loaded, -1 missing */
  signed char paint_state[NPACKS]; /* its other paints (wpk_upload_paints): 0 not, 2 going up, 3 first drawing, 1 in GL */
  int low_memory; /* iOS warned: keep only the car models near the maker on show */
  wpk_scene *race_model;
  wpk_scene aero;  /* the player's car in its dress-up aero set, on race_model's textures */
  int aero_pack, aero_set; /* what aero holds (aero_set 0: nothing) */
  /* the dress-up screens' cars in their aero sets A..C (menu_aero): a car pack and set each
 * (the versus' cars flying in may be of several) */
  /* the gem cars' menu bodies (cars/<pack>[_aeroA]_gull.wpk), by GULLDB's row: 1 in, -1 none, 0 not tried */
  wpk_scene gull[GULLDB_N > 0 ? GULLDB_N : 1];
  signed char gull_in[GULLDB_N > 0 ? GULLDB_N : 1];
  wpk_scene menu_aero[MENU_AERO_SLOTS];
  int menu_aero_pack[MENU_AERO_SLOTS], menu_aero_set[MENU_AERO_SLOTS], menu_aero_in[MENU_AERO_SLOTS];
  /* a versus' other cars dressed up as their profiles say (vs_dress; their aero sets in
   * menu_aero's slots, menu_aero_want) */
  vs_dress_t rival_dress[CAR_RIVALS];
  int rival_pcb[CAR_RIVALS]; /* the machine each versus rival is */
  int rival_tune[CAR_RIVALS][2]; /* a versus rival's power and handling levels (its parts: exhaust, roll cage, the Celsior's) */
  /* the dress-up wheels in GL (wheel_model, wheel_sync): menu_state.wheel's value each
   * holds, how far it is (WHEEL_*), when last wanted; the one the menus last showed */
  wpk_scene wheel[WHEEL_SLOTS];
  int wheel_id[WHEEL_SLOTS], wheel_state[WHEEL_SLOTS];
  unsigned wheel_used[WHEEL_SLOTS], wheel_tick;
  int wheel_shown;
  /* the wheel GET screen's model (get_wheel_model), the same way */
  wpk_scene get_wheel;
  int get_wheel_id, get_wheel_ok;
  /* the Maxi Coin (data/coin.wpk) while its screen is up: 0 not in GL, 1 there, -1 missing */
  wpk_scene coin;
  int coin_ok;
  /* the floor grid under the ghost battle's cars coming in (data/tgfloor.wpk), the same way */
  wpk_scene tgfloor;
  int tgfloor_ok;
  /* the traffic's models (tools/stage/pack_traffic.sh), by CAR_TRAFFIC_* */
  wpk_scene traffic[CAR_TRAFFIC_MODELS];
  char data_dir[1024];
  int options_global; /* the OPTION screen's choices from save_dir/option (options_load) */
  char save_dir[1024]; /* where perf.log, the saves (records<n>, garage<n>, slot) and timezone go (app_save_dir) */
  int quit_now; /* QUIT GAME pressed twice (app_input): the game closes (app_exit_requested) */
  int sd_exit; /* the save data screen's import is ready: the game closes (app_exit_requested) */
  /* the arcade's junction arrow boards (coursearrow), one object per junction block, by time zone */
  wpk_scene arrows[2];
  char arrow_names[MAX_ARROWS][48];
  int n_arrows;
  unsigned char arrow_visible[MAX_ARROWS];
  unsigned char arrow_switched[MAX_ARROWS]; /* named in the junction block table */
  int hk_arrow; /* Hakone's board shown: 0 none, 1 hk_for, 2 hk_back */
  int arrow_table_ready;
  /* the course selects' 3D miniature of Tokyo (clMiniatureCourse, src/minicourse.h) */
  /* the car's aura (data/aura.wpk, tools/stage/pack_aura.py): object colour * 5 + layer, 20 + colour its glow */
  wpk_scene aura;
  unsigned char aura_visible[24];
  wpk_scene mini;
  unsigned char mini_visible[MINI_OBJECTS];
  const mini_course *mini_shown; /* the card it shows (NULL off the course selects) */
  int mini_objects;              /* the pack's objects (minicourse.names' lines) */
  float mini_from[2][3];         /* the camera and aim it moves from */
  int mini_move, mini_frame;
  car_state car;
  hud_state hud;
  menu_state menu;
  /* Local split-screen multiplayer & NPC Versus (2P-4P + 1P Full-Screen CPU Versus) */
  int local_phase; /* 0: off, 1: car select, 2: map vote, 3: post-map tuning, 4: racing, 5: results, 6: loading and the cars coming in (between 3 and 4) */
  int local_n;     /* the cars in the race: 2 .. CAR_VERSUS_MAX */
  int local_npc_mode; /* 1: Single Player -> Versus Battle -> NPC VERSUS (P1 saved garage car + full-screen arcade HUD) */
  int local_full_1p;  /* 1: render full-screen 1P viewport + full arcade Versus HUD */
  int local_cpu[CAR_VERSUS_MAX];      /* 1: seat driven by Tactical Battle AI */
  int local_cpu_diff[CAR_VERSUS_MAX]; /* per-seat difficulty (AI_EASY..AI_ACE) */
  int local_ai_boost;    /* 1: authentic WMMT trailing boost, 0: pure raw pace */
  int local_cpu_tune_t;  /* frames to display Tuning screen in All-CPU mode before race starts */
  ai_slot local_ai[CAR_VERSUS_MAX];
  car_input local_last_in[CAR_VERSUS_MAX];
  menu_state local_menu[CAR_VERSUS_MAX];
  menu_state local_load;  /* phase 6's screens: a versus' loading page and MENU_VS_MATCH */
  int local_load_in, local_load_skip, local_load_t; /* ... the cars have come in, OK pressed, its frames */
  car_state local_car[CAR_VERSUS_MAX];
  hud_state local_hud[CAR_VERSUS_MAX];
  unsigned local_kb[CAR_VERSUS_MAX];
  int local_cam[CAR_VERSUS_MAX];
  int local_pack[CAR_VERSUS_MAX], local_paint[CAR_VERSUS_MAX], local_hp[CAR_VERSUS_MAX], local_power[CAR_VERSUS_MAX], local_handling[CAR_VERSUS_MAX];
  vs_dress_t local_dress[CAR_VERSUS_MAX]; /* what each car wears */
  int local_parts_at;                    /* how far local_parts_step is */
#ifndef FURA_LITE
  menu_standing local_result; /* the page after the race; n 0: not open yet */
  float local_left[CAR_VERSUS_MAX]; /* metres each car had to go as the race ended */
#endif
  int local_teams, local_first_car, local_fixed, local_stock; /* this race's teams (0 none), TEAM WIN, START ORDER and CAR PARTS (menu_state.crowd) */
  unsigned char local_team[CAR_VERSUS_MAX]; /* each seat's team (biglobby.h), 0 none */
  int local_ramp, local_course, local_zone, local_km;
  double local_area_at, local_final_at;
  int local_paused, local_pause_by, local_pause_sel, local_res_sel, local_over_frames;
  uint8_t local_pkt[CAR_VERSUS_MAX][CAR_LINK_PACKET];
  int local_pkt_ok[CAR_VERSUS_MAX];
  int in_menu; /* the front end is up; the race starts once a course is chosen */
  int paused;  /* the race is frozen under its pause menu */
  /* Open Free Roam state (v1.3.0: Stock City Unchained or Custom .F3DLC Open-World Map) */
  wpk_scene fr_track;
  col_world fr_col;
  int fr_active;
  int fr_custom_map;
  int fr_load; /* a custom map on its way in, under its loading page (FR_LOAD_*) */
  int fr_spawn_idx;
  char fr_pack_id[64];
  /* DLC course (v1.3.3): a Tier A route on a stock city (dlc_tier_a) or a Tier B track (track_on, the gates run by track.c) */
  char dlc_course_id[64];
  dlc_pack track_pk; /* the Tier B pack on the road: a copy, as track.c keeps its gates and the list of packs can move */
  char dlc_course_name[64];
  int dlc_tier_a, track_on, track_prev_ok, track_finish_shown;
  float track_t, track_prev[3], track_start[4], track_toast_s;
  char track_msg[48];
  int flash_on; /* a headlight flash (three blinks) is running */
  unsigned flash_t0; /* the arcade frame it began on */
  int track_ready; /* as load_news.track: the loading's (the menus see seen.track) */
  int start_ready; /* as load_news.start */
  int pre_wait;    /* frames the race's title page has waited for the loading */
  int pre_frames;  /* and has been up (perf.log) */
  int goal_hold, goal_held; /* a story race's goal: the ticks the game has been held for the rival's last line (0 not held); the hold is over */
  int count_shown; /* the start's countdown as the console last showed it (app_frame) */
  /* the loading (load_unit), by the menu frames or by a thread of its own (app_loader) */
  pthread_mutex_t load_mx;
  pthread_cond_t load_cv;
  int loader_up; /* the thread is there (it says so itself) */
  int loader;    /* the menus know it is: the frames leave the loading to it */
  int load_run;  /* it may load: the menus are up and so is the app */
  int load_busy; /* it is in a load_unit */
  int load_idle; /* it found nothing to do and waits for the menus' next frame */
  double frame_start; /* the menu frame's (app_frame) */
  double load_until;  /* the thread loads between a menu frame's end (app_frame_done) and this */
  int load_hurry;     /* the menus wait for the loading (NOW LOADING, the race title, the boot logos) */
  int load_wait;      /* the car select's NOW LOADING: nothing on show but it */
  int load_units;     /* the thread's steps and their time, for perf.log (under load_mx) */
  double load_ms;
  int away;      /* the app is in the background, where iOS allows no GL */
  load_wants wants;
  load_news pub, seen; /* as the loading has it, and the menus' copy */
  render_params rp;
  int fb_w, fb_h;
  int camera; /* 0 the arcade's view behind the car, 1 its roof view */
  float fps;
  int interp;          /* smooth motion for this race: the arcade's steps run on the clock's time and the picture is blended between the last two (app.c car_pose) */
  float interp_acc;    /* the time since the last step, in steps (0..1): how far the picture is from the previous state to the current one */
  float interp_alpha;  /* what the render uses this frame (1: the current state as it is) */
  float interp_use;    /* the time this frame moved the picture by (frame_time) */
  char error[512];
  /* frame timing of the race, for hunting hitches: perf.log in the data folder */
  FILE *perf;
  double race_time, max_phys, max_render;
  int perf_frames, odd_steps, slow_frames;
  /* render_hq's governor: a window's frames, those that missed; the level, the lowest it
   * may go back up to, the frames since it last went up */
  int gov_frames, gov_slow, gov_level, gov_floor, gov_since_up;
  int gov_fixed; /* the level stays (app_gpu_lost) */
  int gov_mali;  /* a Mali: no size steps in a race, only effects (issue 117: its driver lost the GPU right after one; MT3DX_MALI_STEPS=1 allows them) */
  int gov_fx;    /* render_hq_fixed as hq_apply last set it (a Mali, or DYNAMIC RESOLUTION off) */
  int gov_off;   /* DYNAMIC RESOLUTION off, as hq_apply last had it */
  int gov_views, gov_keep[5][2]; /* gov_for: how many views the level is for, and each number's level and floor meanwhile */
  double present_ms; /* the last frame's wait in presentRenderbuffer (app_frame_done) */
  double seg[8];     /* the race frame's render, by part (perf_frame) */
  int race_frames; /* frames since the race started */
  /* the overhead reflection (render_overhead, not the arcade's): off for a test
   * (WMMT_NO_OVERHEAD); this frame's map drawn for the player's car, its batches and ms */
  int no_over, over_drawn, over_draws, over_tris;
  int scene_w, scene_h; /* the race frame's target size (render_screen_env) */
  int bm_shown, bm_draws, bm_tris; /* the back mirror this frame (draw_backmirror) */
  double bm_ms;
  double over_ms;
  float tilt; /* the iPad's turn about the screen's normal (app_tilt), radians */
  int no_sharp; /* test: WMMT_NO_SHARPEN */
  int ao_test;  /* test: WMMT_AO=0 or 1 over the OPTION screen's (-1 none) */
  /* an iPhone (app_wide): the screen edge layout px wider than 4:3 on each side, and the
   * A4's cuts (phone): no sharpening, overhead map, radial blur or map gloss, shorter
   * building ranges, the traffic only near, few car models kept */
  float edge;
  int phone;
  int console; /* app_console: a phone of today's (Android), everything on and further */
  int aniso;   /* the textures' anisotropic degree (save_dir/graphics, "aniso N"; 1 off) */
  int parts_vip; /* the Celsior's gold emblem, clear tail lamps and smoked glass ("vip 0" leaves them off) */
  int parts_susp;      /* a tuned car's body sits lower on its tyres (the suspension kit; save_dir/graphics "susp 0" leaves it up) */
  int parts_rollcage, parts_exhaust; /* a tuned car shows its roll cage / its tuned exhaust (save_dir/graphics: "rollcage 0", "exhaust 0" leave them off) */
  int sharp_rest, sharp_rested; /* frames the sharpening sits out yet; of perf_frame's 600 */
  int time_shown;  /* the whole seconds left the console shows, for its ticks */
  int ten_rival_on; /* the 10-in-a-row's rival its approach sound was played for (-1: none yet) */
  int ten_freeze;   /* frames left of a beaten 10-in-a-row rival's still, negative frame */
  int ten_beaten_on; /* that frame's play state 9 has been seen (till it goes) */
  int ten_bgm_off;  /* the last rival is beaten: no race BGM */
  const char *ten_first; /* the 32-man level's first song (NULL: none picked yet) */
  int ten_bgm_round; /* the rivals beaten when the white flash of the last cutscene came: the loop it plays (app_bgm_next) */
  int ten_mute;     /* the car's sound is off: from the start and from each beaten rival till its countdown is past the 2, for good after the last */
  int ten_white;    /* frames since the 10-in-a-row's white went up (0: none) */
  int sign, sign_t; /* the route sign over the car, and frames to its next sound */
  /* the save's bests (data_dir/records), by board (MENU_RANK_BOARDS: the arcade's gearbox, a modded car's own gears) */
  struct {
    int best_ms[CAR_COURSES]; /* the player's best time on each course, 0 = none */
    struct { int course, pack, ms; } car_best[CAR_BEST_MAX]; /* the best of each car type (model pack; the second board: cardlc_key) on each course */
    int n_car_best;
  } bests[MENU_RANK_BOARDS];
  int race_pack;   /* the race's car (CARDB pack) */
  /* the titles (src/title.h): the card before the race (judgeTitle's PRE) and its mileage then */
  title_card title_pre;
  double title_odo0;
  /* the CPU rivals: the race's first (RIVALDB, -1 none; the others are the rows after it,
   * rival_rows), and each one's car model and paint (rival_look) */
  int rival, n_rival, rival_pack[CAR_RIVALS], rival_paint[CAR_RIVALS];
  int rival_env;   /* a test's rival (env WMMT_RIVAL), -1 none */
  int story_race;  /* the select's race to run next (0 the first; some selects have two) */
  /* a story select's realtime movie before its race (car_movie_start): frames run and its
   * length (0: none playing), how it fades out, the race to start after it, and the models
   * of its cars 1..3 */
  float movie_frame, movie_len;
  int movie_fade, movie_in;
  /* a select's race after its first: frames left of its fade in (the previous race's
   * STORYRACE_FADE: clRaceThread::run's setFade(0, 1, 1/3)) over its movie, and that fade */
  int period_in, period_fade;
  /* a movie after the select's last race (clEffStoryType's period after it: episode 14's TO BE CONTINUED): 1 playing, 3 held under the result, 2 played; the race's end
   * kept through it (car_movie_start clears the car) and the frames its show has stood held at its end */
  int epilogue, epi_hold;
  car_race epi_race;
  car_spec race_spec;
  int race_traffic; /* the time attack race has the traffic on (no records kept) */
  car_rival race_rv[CAR_RIVALS];
  int race_nrv, race_course;
  wpk_scene *movie_model[CAR_RIVALS];
  int movie_pack[CAR_RIVALS]; /* the pack of each (-1 none) */
  int movie_paint[CAR_RIVALS];
  wpk_scene *rival_model[CAR_RIVALS];
  /* the 10-in-a-row's rivals in order (its one rival on the road changes each round): their
   * car models and paints */
  int n_ten, ten_pack[CAR_TEN_RIVALS], ten_paint[CAR_TEN_RIVALS];
  float top_kmh;   /* the race's top speed so far */
  /* the online versus (net.c): this app's id at the server, when it asked to connect, the race
   * the host started (net_take_go), and the other cars in the race on the road (0: no versus;
   * they are rivals 0.. in PCB order) */
  uint32_t vs_id;
  double vs_asked;
  char vs_trav_note[64]; /* getting through the routers, while connecting (punch.h): the screen's note then */
  /* the area vote, as its host: when it opened, when the result was out; the time zone vote's
  * the same and when the race was asked for */
  double vs_area_at, vs_final_at;
  double vs_day_at, vs_day_final_at, vs_day_started, vs_tune_at;
  /* the race loaded: frames waited for the others', the machines (by PCB) seen loaded */
  int vs_wait, vs_seen_loaded, vs_loaded_sent;
  ai_slot fc_ai; /* the Free Cam's CPU driver (AUTO: CPU) */
  int fc_ai_diff; /* the level fc_ai was set up at (-1: not yet) */
  int fc_car;     /* the seat the Free Cam followed at its last frame */
  float fc_gas;   /* its gas as last given (eased) */
  ai_slot vs_ai; /* optional AI driver for LAN/Online Versus benchmarking (G.menu.vs.ai_driver > 0) */
  net_go vs_go;
  float key_edge; /* app_key_edge */
  int vs_all_out; /* the versus host's GO ALL OUT (its GO's ramp, bit 5) */
  int vs_timer_off; /* the versus host's TIME LIMIT off (its GO's ramp, bit 6) */
  int vs_rules; /* and its traffic (its GO's rules, net.h NET_RULE_*) */
  float range_base[3]; /* the maps' draw ranges for this player (render_params.range) at DRAW DISTANCE's ARCADE */
  float view_far;      /* the race view's far plane (20000, the arcade's, times DRAW DISTANCE's MENU_FAR_K) */
  int restart;      /* the pause menu's RESTART: menu_frame starts the race again without the menus */
  int bgm_gap;      /* frames app_bgm gives no song (a restart: the race's song from its start) */
  int vs_race;
  int gh_race;      /* the race is a ghost battle (its ghost is rival 0) */
  int dressed;      /* its rivals wear a player's parts (rival_dress, rival_tune): a versus, a ghost battle */
  ghost_query gh_q; /* what is asked of the store for it: the ghost's run before, the result after */
  int gh_run;       /* the run asked for: 0 not yet, 1 under way, 2 there (or none to be had) */
  int gh_submit;    /* the result: 1 waiting for the player's own run to be whole, 2 sent */
  ghost_race gh_res;
  int vs_song;      /* the host's: its song for everyone's race */
  int practice_go;  /* the online lobby's PRACTICE: its own HP screen done, its race to start (practice_ramp: the GO's ramp byte) */
  int practice_ramp;
  const char *practice_pull; /* its race to be left for the lobby, with this note (vs_practice_pull) */
  int vs_closed;    /* a race's frames since the host closed the game (or went quiet): its notice */
  const char *vs_closed_msg; /* what the screen after it says (NULL: the host closed the game) */
  double vs_prog_t; /* the race's clock last moved at (the hang check), 0 not started */
  unsigned vs_prog_tick;
  unsigned char vs_left[CAR_LINK_MACHINES]; /* the machines (PCB) that left the race on the way */
  int vs_left_n, vs_left_t, vs_forfeit; /* how many left; frames of the latest one's notice; the round ended by all the others leaving */
  char vs_left_msg[96];
} G;
/* whether the camera the picture is drawn from is the chase one (the view the last arcade step read: G.camera is the player's press, which a frame in two (120 Hz) comes before the step that moves the camera, and the car, its halos and the reflections were drawn for the new view from the old one) */
#define CAM_CHASE() (G.car.view != CAR_VIEW_ROOF || G.car.cinematic)
/* Map cycle index 0..7 (ARCADE, DYNAMIC, ACTION, NO HESI, DRIFT, DRONE, HOOD, BUMPER) <-> CAR_VIEW_* */
#ifdef FURA_LITE
#define CAM_CYCLE_COUNT 2
static const int CAM_CYCLE_VIEW[CAM_CYCLE_COUNT] = {
  CAR_VIEW_BEHIND, CAR_VIEW_ROOF
};
static const char *const CAM_CYCLE_NAME[CAM_CYCLE_COUNT] = {
  "CHASE CAM", "BUMPER CAM"
};
#else
#define CAM_CYCLE_COUNT 8
static const int CAM_CYCLE_VIEW[CAM_CYCLE_COUNT] = {
  CAR_VIEW_BEHIND, CAR_VIEW_CHASE, CAR_VIEW_ACTION, CAR_VIEW_NOHESI,
  CAR_VIEW_DRIFT, CAR_VIEW_DRONE, CAR_VIEW_HOOD, CAR_VIEW_ROOF
};
static const char *const CAM_CYCLE_NAME[CAM_CYCLE_COUNT] = {
  "ARCADE CHASE", "DYNAMIC CHASE", "ACTION CAM", "MOUNTED CAM",
  "DRIFT CAM", "DRONE CAM", "HOOD CAM", "BUMPER CAM"
};
#endif
/* the chase distance the camera now in use has: its own once the V key set one, else OPTION's CAMERA DISTANCE */
static int chase_dist_eff(void) {
  int d = G.menu.chase_dist_cam[G.camera % 8];
  return d >= 0 && d <= 3 ? d : G.menu.chase_dist;
}
static double cam_toast_at = 0.0;
static char cam_toast_msg[48] = { 0 };
static double now_ms(void);
static void cam_toast_text(const char *s) {
  if (!s) return;
  if (freecam_active()) { /* (it has a line of its own for them) */
    freecam_note(s);
    return;
  }
  snprintf(cam_toast_msg, sizeof cam_toast_msg, "%s", s);
  cam_toast_at = now_ms();
}
static void cam_toast_show(int idx) {
  int i = ((idx % CAM_CYCLE_COUNT) + CAM_CYCLE_COUNT) % CAM_CYCLE_COUNT;
  cam_toast_text(CAM_CYCLE_NAME[i]);
}
static void cam_toast_draw(void) {
  if (cam_toast_at <= 0.0 || !cam_toast_msg[0]) return;
  double age = now_ms() - cam_toast_at;
  if (age >= 1200.0) { cam_toast_at = 0.0; return; }
  float a = age > 900.0 ? (float)((1200.0 - age) / 300.0) : 1.0f;
  const char *s = cam_toast_msg;
  float px = 2.4f, tw = hud_ui_text_width(s, px);
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, G.fb_w, G.fb_h);
  hud_ui_begin_px((float)G.fb_w, (float)G.fb_h);
  float bx = 0.5f * ((float)G.fb_w - (tw + 28.0f)), by = 46.0f;
  hud_ui_rrect(bx, by, tw + 28.0f, 32.0f, 6.0f, 0.05f, 0.06f, 0.10f, 0.80f * a);
  hud_ui_text(s, bx + 14.0f, by + 7.0f, px, 1.0f, 0.72f, 0.25f, a);
  hud_ui_end();
}

static void vs_ip_load(void);
static void online_load(void);

/* iOS 6 has no clock_gettime */
static double now_ms(void) {
#ifdef __APPLE__
  static mach_timebase_info_data_t tb;
  if (!tb.denom) mach_timebase_info(&tb);
  return (double)mach_absolute_time() * tb.numer / tb.denom * 1e-6;
#else
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6;
#endif
}

/* the time a menu frame may take with its loading (the course, car models), from its start,
 * the GPU's part included (load_step); more on the race's title page, which is there for
 * the loading, and in the maker logos the app boots into, which cannot be skipped for it
 * (menu_booting): both then run at an even 30 fps. And the loading's least share, however
 * long the menu's own drawing took. */
#define LOAD_MS 12.0
#define LOAD_PRE_MS 24.0
#define LOAD_MIN_MS 3.0
/* On a Switch the wait for the GPU before the loading (load_step's first glFinish) is a wait for the screen's next refresh too, most of a frame: a page that is there for
 * the loading has its time from after it (just under three refreshes, 20 pictures a second), or it loads 10 ms of every 27. */
#ifdef __SWITCH__
#define LOAD_PAGE_MS 46.0
#define LOAD_BATCH_MS 4.0 /* and its small steps go to the GPU together */
#endif
/* the race's own share for first-drawing the course ahead (wpk_prewarm), and how far ahead */
#define WARM_MS 2.0
#define WARM_MARGIN 6000.0f

/* where each course's race starts: the camera's place at its first frame (car_start, the
 * same on both time zones' maps). The loading first-draws the map from there out. */
static const float START[CAR_COURSES][3] = {
  { 3047, 258, -27446 }, { 822, 124, 5482 }, { 35228, 18, 29159 },
  { 647, 124, 5496 }, { 35371, 18, 29427 }, { -38825, 52, 151331 },
  { -2988, 173, -11315 }, { 7821, 123, -7066 }, { -48658, 123, 1563 },
  { -16265, 103, -48750 }, { -4147, 53, 25205 }, { 10909, -77, 46167 },
  { -48220, 134, 180594 }, { -7196, 53, 33105 }, { -16265, 103, -48750 }, { 101, 294, -351 }, /* (issue 73's: the car's place a second in, MT3DX_KMLOG) */
};

/* the build, for telling the pushes apart in perf.log */
#define PORT_BUILD PORT_VERSION /* (menu.h) */
#define PHONE_TRAFFIC_FAR 3000.0f /* an iPhone draws the traffic this near (0.1 m, as G.rp.range) */

/* the app's resident memory in MB (iOS 6 warns the app around 300 to 400 on the iPad 3) */
static double resident_mb(void) {
#ifdef __APPLE__
  struct task_basic_info info;
  mach_msg_type_number_t n = TASK_BASIC_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_BASIC_INFO, (task_info_t)&info, &n) == KERN_SUCCESS)
    return (double)info.resident_size / 1048576.0;
#elif defined(__ANDROID__)
  FILE *f = fopen("/proc/self/statm", "r");
  long pages = 0, rss = 0;
  if (f) {
    if (fscanf(f, "%ld %ld", &pages, &rss) != 2) rss = 0;
    fclose(f);
  }
  return (double)rss * 4096.0 / 1048576.0;
#endif
  return 0;
}

#define BENCH_SEED 0x12345678u
/* ---------- The benchmark's recorder (docs/features/BENCHMARK.md; the scenes and the report: bench_scene and on). In memory, nothing is written while a race runs ---------- */
#ifdef FURA_LITE
static int bench_on(void) { return 0; }
static int bench_free(void) { return 0; }
static int bench_quit(void) { return 0; }
static int bench_stop(void) { return 0; }
static int tr_on(void) { return 0; }
static const char *test_env(const char *key) {
  char name[48];
  snprintf(name, sizeof name, "MT3DX_%s", key);
  return getenv(name);
}
static void bench_step(const car_race *r) { (void)r; }
static void bench_record(float dt, int steps, double phys, double draw) { (void)dt, (void)steps, (void)phys, (void)draw; }
void app_bench_enable(const char *backend, int auto_run, float seconds) { (void)backend, (void)auto_run, (void)seconds; }
void app_bench_flush(void) {}
void app_share_hook(void (*share)(const char *text)) { (void)share; }
#else
static char bench_text[8192]; /* the last run's report */
#define BENCH_ROOM 160000 /* a run's frames: 45 s of each scene at 1100 a second */
static struct {
  int on;           /* a run: 1 from EXTRAS, 2 the Switch debug build's or MT3DX_BENCH_AUTO's (it closes the game after it) */
  int scene, steps; /* its scene now (BENCH_*), and the race's steps in it, from GO */
  int len;          /* the steps counted in a scene (BENCH_STEPS; less only for a test) */
  volatile int stop; /* the player wants out, or the app is away (another thread's) */
  int debug, wants, quit; /* the debug build: every race is recorded; a run is to start by itself; and the game to close */
  char backend[24];
  int looked, late; /* the GPU: the step of the last look at it, the frames still held up by it */
  int n, room;
  bench_sample *s;
  menu_state *keep; /* the player's own, put back after the run */
  int keep_level, keep_floor;
  float ema_dt, ema_phys, ema_draw, ema_swap;
} G_BENCH;
static int bench_on(void) { return G_BENCH.on; }
static int bench_free(void) { return G_BENCH.on && !G.in_menu; } /* (its races, on a desktop: no vsync, no limit) */
static int bench_quit(void) { return G_BENCH.quit; }
/* the player presses BACK (the pause key: bench_tick), or leaves the app: 1 when that ends a run (bench_tick) */
static int bench_stop(void) { return G_BENCH.on && (G_BENCH.stop = 1); }

/* ---------- The test version (docs/dev/TEST_VERSION.md; the tests: testrun.h; its screens: tr_tick and on) ---------- */
enum { TR_OFF, TR_LIST, TR_CARD, TR_HAND, TR_RUN, TR_ASK };
static struct {
  int at;          /* TR_* */
  int sel, button; /* the test (TR_N: SEND), the button chosen on a card */
  int page, n, at_page[TR_N]; /* the list's page, and the tests on it */
  char dev;        /* the device, as tr_test.on has it; 0 shows every test */
  int hand;        /* the test is one by hand; 2: outside of the game */
  float hold;      /* how long both sticks are pressed, or the finger is on the line at the bottom (< 0: neither) */
  unsigned sticks;
  void *finger;
  int scene, held; /* the scene of it that runs, the frames since it was opened */
  int cam_on, frames; /* its Free Cam is open; the frames measured */
  double sum;  /* their length, s */
  float since, worst, ema; /* sum as the scene began; the longest; a frame now, smoothed */
  int in_frames; /* the same of the cars coming in */
  float in_sum, in_worst;
  int stop;        /* the tester wants out of the race */
  char msg[160];
  tr_result r[TR_N];
  menu_state *keep; /* the menus as they were, */
  int keep_fc[8];   /* and the Free Cam's settings */
} TR;
static int tr_on(void) { return TR.at >= TR_RUN && !TR.hand; } /* (a test runs, or waits for its answer: its settings, not the player's. One by hand is a usual game) */
static const char *tr_now(const char *key) { return TR.at == TR_RUN || TR.at == TR_HAND ? tr_value(tr_scene(TR_TESTS[TR.sel].run, TR.scene), key) : NULL; }
/* a hook of the local races (docs/TESTING.md), its name without MT3DX_: as the test that runs says, else the environment's */
static const char *test_env(const char *key) {
  char name[48];
  if (TR.at == TR_RUN || TR.at == TR_HAND) return tr_now(key);
  snprintf(name, sizeof name, "MT3DX_%s", key);
  return getenv(name);
}

/* a step of the race: from GO on they count */
static void bench_step(const car_race *r) {
  if (!G_BENCH.on || r->play_state != 2 || r->countdown > 0.0f || ++G_BENCH.steps != BENCH_WARM + G_BENCH.len) return;
  fprintf(stderr, "bench: %s, step %d:", BENCH_ID[G_BENCH.scene], G_BENCH.steps); /* (where every car is: the same in each run, or the numbers are not of the same race) */
  if (!G.local_phase) fprintf(stderr, " %.2f %.2f", (double)G.car.pos[0], (double)G.car.pos[2]);
  for (int i = 0; !G.local_phase && i < G.n_rival; ++i) fprintf(stderr, " | %.2f %.2f", (double)G.car.rival_body[i][12], (double)G.car.rival_body[i][14]);
  for (int p = 0; G.local_phase && p < G.local_n; ++p) fprintf(stderr, " | %.2f %.2f", (double)G.local_car[p].pos[0], (double)G.local_car[p].pos[2]);
  fprintf(stderr, "\n");
}

static void bench_record(float dt, int steps, double phys, double draw) {
  if (!G_BENCH.on && !G_BENCH.debug) return;
  float *ema[4] = { &G_BENCH.ema_dt, &G_BENCH.ema_phys, &G_BENCH.ema_draw, &G_BENCH.ema_swap };
  const float now[4] = { dt * 1e3f, (float)phys, (float)draw, (float)G.present_ms };
  for (int i = 0; i < 4; ++i) *ema[i] += (*ema[i] > 0.0f ? 0.08f : 1.0f) * (now[i] - *ema[i]);
  if (G_BENCH.on && (G_BENCH.steps <= BENCH_WARM || G_BENCH.steps > BENCH_WARM + G_BENCH.len)) return;
  if (G_BENCH.n < G_BENCH.room)
    G_BENCH.s[G_BENCH.n++] = (bench_sample){ (unsigned char)(G_BENCH.on ? G_BENCH.scene : BENCH_RACE), G_BENCH.late > 0, (short)steps, now[0], now[1], now[2], now[3], -1.0f };
  if (G_BENCH.late > 0) G_BENCH.late--;
}

/* Now and then how long the GPU needs once the CPU is done with a frame: it starts with nothing to do and is waited for. That holds up this frame and the next
 * few, which do not count. */
static int bench_look(void) {
  if (!G_BENCH.on || G_BENCH.steps <= BENCH_WARM || G_BENCH.steps - G_BENCH.looked < BENCH_GPU_EVERY) return -1;
  G_BENCH.looked = G_BENCH.steps, G_BENCH.late = 4;
  glFinish();
  return G_BENCH.n;
}
static void bench_looked(int n) {
  if (n < 0) return;
  const double t = now_ms();
  glFinish();
  if (G_BENCH.n > n) G_BENCH.s[n].gpu = (float)(now_ms() - t);
}

static void bench_draw_overlay(void) {
  if (!G_BENCH.on && !G_BENCH.debug) return;
  char line[128];
  const float fps = G_BENCH.ema_dt > 0.1f ? 1000.0f / G_BENCH.ema_dt : 0.0f;
  if (G_BENCH.on) {
    const int pct = 100 * (G_BENCH.steps - BENCH_WARM) / G_BENCH.len;
    snprintf(line, sizeof line, "BENCHMARK %d / %d   %s   %d%%   %.0f FPS   PAUSE OR BACK STOPS IT", G_BENCH.scene + 1, BENCH_SCENES, BENCH_TITLE[G_BENCH.scene], pct < 0 ? 0 : pct > 100 ? 100 : pct, (double)fps);
  } else
    snprintf(line, sizeof line, "DEBUG [%s] %.1f FPS | phys %.1fms | draw %.1fms | swap %.1fms", G_BENCH.backend, (double)fps, (double)G_BENCH.ema_phys, (double)G_BENCH.ema_draw, (double)G_BENCH.ema_swap);
  const float px = 2.0f * (float)G.fb_h / 720.0f, tw = hud_ui_text_width(line, px);
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, G.fb_w, G.fb_h);
  hud_ui_begin_px((float)G.fb_w, (float)G.fb_h);
  hud_ui_rect(0.5f * ((float)G.fb_w - tw) - 4.0f * px, 0.0f, tw + 8.0f * px, 12.0f * px, 0.04f, 0.05f, 0.08f, 0.78f);
  hud_ui_text(line, 0.5f * ((float)G.fb_w - tw), 2.5f * px, px, 1.0f, 0.55f, 0.15f, 1.0f);
  hud_ui_end();
}
#endif

static void perf_file(void) {
  char path[1200];
  snprintf(path, sizeof path, "%s/perf.log", G.save_dir);
  if (!G.perf) G.perf = fopen(path, "a");
  if (!G.perf) G.perf = fopen("/tmp/wmmt_perf.log", "a");
}

/* The GPU lost mid-race (Android; a phone's driver that gives up, issue 117): it came right after the 3D's size changed to keep the frame rate, so the
 * next start draws at that level from the beginning and stays on it. save_dir/gpu_lost: the version and the level. Another version starts afresh;
 * lost again, it goes lower still. */
void app_gpu_lost(void) {
  char path[1200];
  int level = G.gov_level + (G.gov_fixed ? 2 : 0);
  level = level < 2 ? 2 : level > 9 ? 9 : level;
  snprintf(path, sizeof path, "%s/gpu_lost", G.save_dir);
  FILE *f = fopen(path, "w");
  if (f) fprintf(f, "%s %d\n", PORT_VERSION, level), fclose(f);
  fprintf(stderr, "the GPU was lost at render_hq level %d (race %.1f s): level %d, fixed, from the next start\n", G.gov_level, (double)G.race_time, level);
  if (G.perf) fflush(G.perf);
}

static void gpu_lost_load(void) {
  char path[1200], ver[32];
  int level;
  snprintf(path, sizeof path, "%s/gpu_lost", G.save_dir);
  FILE *f = fopen(path, "r");
  if (!f) return;
  int n = fscanf(f, "%31s %d", ver, &level);
  fclose(f);
  if (n != 2 || strcmp(ver, PORT_VERSION)) {
    remove(path);
    return;
  }
  G.gov_level = G.gov_floor = render_hq_level(level), G.gov_fixed = 1;
  fprintf(stderr, "render_hq: level %d, fixed (the GPU was lost in an earlier run: %s)\n", G.gov_level, path);
}

/* how much of the course the menus left cold (wpk_prewarm) */
static int cold_chunks(void) {
  int cold = 0;
  for (uint32_t c = 0; G.track.warm && c < G.track.n_chunk; ++c) cold += !G.track.warm[c];
  return cold;
}

static void perf_open(void) {
  perf_file();
  if (G.perf)
    fprintf(G.perf, "--- race, course %d, zone %d, %d of %u chunks cold, title page %.1f s, %.0f MB resident (%s)\n",
            G.menu.course, G.track_zone, cold_chunks(), G.track.n_chunk, G.pre_frames / 60.0, resident_mb(), PORT_BUILD);
  G.pre_frames = 0;
  G.race_time = G.max_phys = G.max_render = 0;
  G.perf_frames = G.odd_steps = G.slow_frames = 0;
  G.race_frames = 0, G.over_drawn = 0;
}

/* how much the overhead map takes over the player's car's environment where it has something */
#define OVER_AMOUNT 1.0f
/* the OPTION screen's FSR sharpening (RCAS's sharpness: 1 most, each stop down halves it) */
#define SHARP_AMOUNT 0.8f
/* after a race frame that missed its vsync the sharpening's pass (the GPU's to spare: some
 * 3 ms of the A5X's) sits out this many frames, so a heavy stretch of the road keeps 60 */
#define SHARP_REST 120

/* the parts of a race frame's render (G.seg) */
enum { SEG_SKY, SEG_OPAQUE, SEG_CUTOUT, SEG_BLEND, SEG_LIGHTS, SEG_WARM, SEG_BLUR, SEG_HUD, SEGS };

/* A line for each frame that missed its vsync or ran slow, and a summary every 10 s. The
 * slow ones say where the render's time went and how long the frame before waited for the
 * GPU in presentRenderbuffer. */
/* the level for a local race of so many views (0: menus and a race of one's own): each keeps its own, four views need far fewer pixels */
static void gov_for(int views) {
  if (views == G.gov_views || !G.hq_on || G.gov_fixed || bench_on()) return;
  G.gov_keep[G.gov_views][0] = G.gov_level, G.gov_keep[G.gov_views][1] = G.gov_floor;
  G.gov_views = views;
  G.gov_level = render_hq_level(G.gov_keep[views][0]), G.gov_floor = G.gov_keep[views][1];
  G.gov_frames = G.gov_slow = G.gov_since_up = 0;
}
/* the frame rate's steps of render_hq_level, once a race frame. size: only the picture's size counts (the split views, which have
 * none of the effects): a level that leaves it as it is is passed over */
static void gov_frame(int slow, int size) {
  if (!G.console || G.gov_fixed || bench_on() || (size && G.gov_fx)) return; /* (a benchmark: the same picture to its end) */
  /* (render_hq_fixed: effects alone) */
  static float fake = -1.0f; /* (test: MT3DX_GOV_SLOW=<s> every frame counted slow until the race's second s) */
  if (fake < 0.0f) fake = getenv("MT3DX_GOV_SLOW") ? (float)atof(getenv("MT3DX_GOV_SLOW")) : 0.0f;
  G.gov_slow += slow || (float)G.race_frames / 60.0f < fake;
  if (G.gov_since_up) G.gov_since_up++; /* (0: never went up) */
  int window = G.gov_slow ? (size ? 60 : 120) : 1200, level = G.gov_level, d = 0; /* (split views may run at 20 fps, in slow motion: sooner there) */
  if (++G.gov_frames < window) return;
  if (G.gov_slow > 3) {
    if (G.gov_since_up && G.gov_since_up < 1800 && level < render_hq_top()) G.gov_floor = level + 1; /* (it went up too soon) */
    d = 1;
  } else if (!G.gov_slow && level > G.gov_floor) d = -1, G.gov_since_up = 1;
  G.gov_frames = G.gov_slow = 0;
  if (!d) return;
  const float was = render_hq_share();
  do {
    if (level + d < 0 || level + d > render_hq_top() || (d < 0 && level <= G.gov_floor)) break;
    const int to = render_hq_level(level + d);
    if (to == level) break; /* (render_hq is off, as on a Switch or where its targets failed: no level to go to) */
    level = to;
  } while (size && render_hq_share() == was);
  if (level == G.gov_level) return;
  G.gov_level = level;
  if (G.perf) fprintf(G.perf, "%7.2fs render_hq level %d (floor %d)\n", G.race_time, G.gov_level, G.gov_floor);
}

static void perf_frame(float dt, int steps, double phys, double render, int warmed, const render_params *rp) {
  G.race_time += dt;
  if (phys > G.max_phys) G.max_phys = phys;
  if (render > G.max_render) G.max_render = render;
  if (steps != 1) G.odd_steps++;
  int slow = dt > 1.5f / 60.0f || phys + render > 12.0;
  if (slow) G.slow_frames++;
  bench_record(dt, steps, phys, render);
  /* 1080p at 60 before any effect: over 3 of 120 frames missing their vsync (a
   * chunk's first draw aside) gives up the next of render_hq's costs; 1200 frames without a
   * miss take one back, unless the level above missed again soon after its last return */
  { /* test: MT3DX_HQ_STEP=<s>:<level> render_hq's level set at the race's second s, as the frame rate's governor would (what changes with it) */
    static float at = -2.0f;
    static int lv;
    static const char *next; /* (more of them after commas) */
    if (at == -2.0f) at = -1.0f, next = getenv("MT3DX_HQ_STEP");
    if (at < 0.0f && next && *next) {
      if (sscanf(next, "%f:%d", &at, &lv) != 2) at = -1.0f;
      next = strchr(next, ',');
      if (next) next++;
    }
    if (at >= 0.0f && G.race_time >= at) {
      G.gov_level = G.gov_floor = render_hq_level(lv);
      fprintf(stderr, "test: render_hq level %d at %.1f s\n", G.gov_level, (double)G.race_time);
      at = -1.0f;
    }
  }
  gov_frame(dt > 1.25f / 60.0f && !rp->new_chunks && !warmed, 0);
  if (!G.perf) return;
  if (slow || rp->new_chunks || warmed)
    fprintf(G.perf,
            "%7.2fs dt %5.1f ms steps %d phys %5.2f ms draw %5.2f ms first drawn %d warmed %d draws %d tris %d pos %.0f %.0f"
            " kmh %.0f | present %.1f over %.1f/%d/%d bm %.1f/%d/%d sky %.1f opq %.1f cut %.1f bl %.1f lights %.1f warm %.1f blur %.1f hud %.1f\n",
            G.race_time, dt * 1e3f, steps, phys, render, rp->new_chunks, warmed, rp->draws, rp->triangles,
            G.car.pos[0], G.car.pos[2], car_kmh(&G.car), G.present_ms, G.over_ms, G.over_draws, G.over_tris, G.bm_ms, G.bm_draws, G.bm_tris, G.seg[SEG_SKY], G.seg[SEG_OPAQUE],
            G.seg[SEG_CUTOUT], G.seg[SEG_BLEND], G.seg[SEG_LIGHTS], G.seg[SEG_WARM], G.seg[SEG_BLUR], G.seg[SEG_HUD]);
  if (++G.perf_frames == 600) {
    char warm[256];
    wpk_warm_stats(warm, sizeof warm);
    fprintf(G.perf, "%7.2fs 600 frames: %d slow, %d not one step, max phys %.2f ms, max draw %.2f ms, %d unsharpened; %s\n",
            G.race_time, G.slow_frames, G.odd_steps, G.max_phys, G.max_render, G.sharp_rested, warm);
    fflush(G.perf);
    G.perf_frames = G.odd_steps = G.slow_frames = G.sharp_rested = 0;
    G.max_phys = G.max_render = 0;
  }
}

/* The menus' frame times, a line every 10 s: the screen, what is loaded, the frames that
 * missed their vsync and the longest, the menu frames' own time (cpu: their code and GL
 * calls) and the loading thread's steps and time, the app's memory. */
static void perf_menu(float dt, double cpu) {
  static int frames, slow, slow_movie;
  static float longest;
  static double cpu_sum, cpu_max, present_sum, present_max;
  frames++;
  /* the last frame's wait in presentRenderbuffer (the GPU's share) and slow frames under a movie */
  if (dt > 1.5f / 60.0f) slow++, slow_movie += app_movie() >= 0;
  if (dt > longest) longest = dt;
  cpu_sum += cpu;
  if (cpu > cpu_max) cpu_max = cpu;
  present_sum += G.present_ms;
  if (G.present_ms > present_max) present_max = G.present_ms;
  if (frames < 600) return;
  perf_file();
  int cars = 0, paints = 0;
  for (int k = 0; k < CARDB_NPACKS; ++k) {
    cars += G.seen.pack[k] == 1;
    paints += G.seen.paint[k] == 1;
  }
  pthread_mutex_lock(&G.load_mx);
  int units = G.load_units;
  double load_ms = G.load_ms;
  G.load_units = 0;
  G.load_ms = 0;
  pthread_mutex_unlock(&G.load_mx);
  if (G.perf) {
    char warm[256];
    wpk_warm_stats(warm, sizeof warm);
    fprintf(G.perf,
            "menu screen %d: course %s%s, %d of %u chunks cold, %d of %d car models, %d with paints (%s); 600 frames: %d slow, "
            "longest %.1f ms, %d under a movie; menu cpu %.1f avg %.1f max ms; present %.1f avg %.1f max ms; loading %d steps %.0f ms; %s; %.0f MB (%s)\n",
            G.menu.screen, G.seen.track == 2 ? "warm" : G.seen.track ? "up" : "loading",
            G.seen.start == menu_ta_course(&G.menu) + 1 ? " (start warm)" : "", cold_chunks(), G.track.n_chunk, cars, CARDB_NPACKS,
            paints, G.loader ? "loading thread" : "in the frames", slow, longest * 1e3f, slow_movie, cpu_sum / frames, cpu_max,
            present_sum / frames, present_max, units,
            load_ms, warm, resident_mb(), PORT_BUILD);
    fflush(G.perf);
  }
  frames = slow = slow_movie = 0;
  longest = 0;
  cpu_sum = cpu_max = present_sum = present_max = 0;
}

const char *app_error(void) { return G.error; }

/* the patched iOS SDK has no plain strcmp for armv7 */
/* (the junction table's Osaka and Hakone names keep their scene prefix, "yazirushi_all:") */
static int same_name(const char *a, const char *b) {
  for (const char *q = b; *q; ++q)
    if (*q == ':') b = q + 1;
  while (*a && *a == *b) a++, b++;
  return *a == *b;
}

/* Hakone's arrow boards (hk_coursearrow_distribution.igb, hk_for and hk_back): no movie processor as the other maps' boards have
 * (tools/stage/pack.py's flipbook), but an igTransformSequence1_5 on the texture matrix, the same for both: 30 keys, each value held
 * from 0.1 s x k to the next (0.0833 s in, then the step), a loop of 1.5 s. Each moves the board's UV window (u 0..0.5, v 0.75..1:
 * the sheet's top left cell, every chevron dim) to one of the sheet's 2 x 4 cells, where one chevron is lit; without it the boards
 * showed that dim cell only, drawn additive (SRC_ALPHA, ONE), hard to see. The keys' 0.1 s a step was far too fast against the
 * arcade (by eye: its own times, in ns as the miniature course's, which play right): played at half that, 0.2 s a step, a 3 s loop;
 * MT3DX_HK_ARROW_SPEED (a multiple of the keys' rate, 0.5 by default) to try others. */
static void hk_arrow_uv(float t, float *u, float *v) {
  static const signed char KEY[15][2] = { { 0, 0 }, { 0, -1 }, { 0, -2 }, { 0, -3 }, { 2, 0 }, { 2, -1 }, { 0, -3 }, { 2, 0 },
                                          { 2, -1 }, { 0, -3 }, { 2, 0 }, { 2, -1 }, { 2, -2 }, { 2, -3 }, { 0, 0 } }; /* (u, v) x 0.25 */
  static float speed = -1.0f;
  if (speed < 0) {
    const char *e = getenv("MT3DX_HK_ARROW_SPEED");
    speed = e && atof(e) > 0.01 ? (float)atof(e) : 0.5f;
    fprintf(stderr, "Hakone's arrow boards: their chase at %.2f x the keys' rate (%.2f s a step)\n", speed, 0.1f / speed);
  }
  int k = (int)(fmodf(t < 0 ? 0 : t * speed, 1.5f) * 10.0f);
  k = k < 0 ? 0 : k > 14 ? 14 : k;
  *u = (float)KEY[k][0] * 0.25f;
  *v = (float)KEY[k][1] * 0.25f;
}

static void load_pause(void);
static void track_set(int ready);

/* Make zone's map the one going up to GL, from the next load_unit on. The other's goes to
 * track_old, which the menu frames free a step at a time (its ten thousand buffers and
 * textures at once held the time zone select for a long moment); the new one waits for that,
 * as the iPad has no room for both. */
/* data_dir/<kind>[_<city>][_night].<ext>: Tokyo's files have no city in their names but its
 * map's (tokyo.wpk) */
static void city_path(char *out, size_t n, const char *kind, int city, int zone, const char *ext) {
  snprintf(out, n, "%s/%s%s%s%s.%s", G.data_dir, kind, city && *kind ? "_" : "", city || !*kind ? CITY_FILE[city] : "",
           zone ? "_night" : "", ext);
  if (zone && access(out, F_OK) != 0) { /* (the smaller data copy leaves the night maps out: the day's, under the night sky) */
    city_path(out, n, kind, city, 0, ext);
    return;
  }
  /* the OPTION screen's HD TEXTURES (Android): a map's pack AI-upscaled into ASTC
   * (upscale_tools, render.c astc_upload) where there is one, <name>.astc.wpk */
  size_t len = strlen(out);
  if (G.hd_maps && same_name(ext, "wpk") && len > 4 && len + 5 < n) {
    char hd[1200];
    snprintf(hd, sizeof hd, "%.*s.astc.wpk", (int)(len - 4), out);
    if (access(hd, F_OK) == 0) snprintf(out, n, "%s", hd);
  }
}

/* G.error for a pack that would not open: the file, and why (the player's copy of the data is
 * what is usually wrong: not there, not readable by the app, or cut short) */
static void load_error(const char *path) {
  struct stat st;
  char why[200];
  unsigned char m[4];
  int fd;
  if (stat(path, &st) != 0)
    snprintf(why, sizeof why, "%s", errno == ENOENT ? "the file is not there" : strerror(errno));
  else if ((fd = open(path, O_RDONLY)) < 0)
    snprintf(why, sizeof why, "the app may not read it (%s): uninstall, install the app, open it once, then copy the data again", strerror(errno));
  else {
    ssize_t n = read(fd, m, 4);
    close(fd);
    if (n != 4 || memcmp(m, "WPK", 3) != 0)
      snprintf(why, sizeof why, "not a WPK file (%lld bytes): damaged or not fully copied, copy it again", (long long)st.st_size);
    else
      snprintf(why, sizeof why, "damaged or not fully copied (%lld bytes), copy it again", (long long)st.st_size);
  }
  snprintf(G.error, sizeof G.error, "cannot load %s: %s", path, why);
}

/* A city's sky boxes, arrow boards (with their names, the scene file's prefix "...:" left
 * out), lights and minimap, those of the other city freed (small: a step at once) */
static void extras_open(int city) {
  char path[1200];
  if (city == G.extras_city) return;
  G.extras_city = city;
  for (int z = 0; z < 2; ++z) {
    wpk_free(&G.sky[z]);
    wpk_free(&G.arrows[z]);
    memset(&G.sky[z], 0, sizeof G.sky[z]);
    memset(&G.arrows[z], 0, sizeof G.arrows[z]);
    city_path(path, sizeof path, "sky", city, z, "wpk");
    if (wpk_load(&G.sky[z], path) == 0) G.sky[z].two_sided = G.sky[z].solid = 1;
    else fprintf(stderr, "no %s, no sky\n", path);
    /* (Hakone's morning dome, hk_sky01_a: drawn opaque, its blend off in the arcade's mesh state: the sky and its clouds are the texture's colour) */
    city_path(path, sizeof path, "arrows", city, z, "wpk");
    if (wpk_load(&G.arrows[z], path) != 0) fprintf(stderr, "no %s, no junction arrow boards\n", path);
  }
  /* the junction table's flags are by board index: a city's own (another city's left the
   * boards of the same indices hidden but at their junctions, push87) */
  G.n_arrows = 0;
  memset(G.arrow_switched, 0, sizeof G.arrow_switched);
  G.arrow_table_ready = 0;
  G.hk_arrow = 0;
  city_path(path, sizeof path, "arrows", city, 0, "names");
  FILE *f = fopen(path, "r");
  char name[256];
  while (f && G.n_arrows < MAX_ARROWS && fscanf(f, "%255s", name) == 1) {
    const char *p = name;
    for (const char *q = name; *q; ++q)
      if (*q == ':') p = q + 1;
    snprintf(G.arrow_names[G.n_arrows++], sizeof G.arrow_names[0], "%s", p);
  }
  if (f) fclose(f);
  city_path(path, sizeof path, "lights", city, 0, "bin");
  if (lights_points(path) != 0) fprintf(stderr, "no %s, no street lights\n", path);
  hud_set_city(city);
}

static int track_open(int city, int zone) {
  char path[1200];
  fprintf(stderr, "track_open: city %d zone %d (was city %d zone %d, track_ready %d)\n", city, zone, G.track_city, G.track_zone, G.track_ready);
  load_pause();
  if (G.track_old.n_batch || G.track_old.n_tex) wpk_free(&G.track_old); /* a third switch in a row */
  G.track_old = G.track;
  memset(&G.track, 0, sizeof G.track);
  track_set(0);
  G.track_city = city;
  G.track_zone = zone;
  G.track_in = 0;
  G.hd_reload = 0;
  extras_open(city);
  city_path(path, sizeof path, "", city, zone, "wpk");
  if (wpk_open(&G.track, path) != 0) return -1;
  G.track_in = 1 + 2 * city + zone;
  return 0;
}

/* a local race's map: the one that is in stays (loading it again took a Switch 20 s and more before every race) */
static int track_use(int city, int zone) {
  if (G.track_in != 1 + 2 * city + zone || G.hd_reload) return track_open(city, zone);
  G.track_zone = zone;
  return 0;
}

/* GL objects of track_old freed a menu frame */
#define TRACK_FREE_STEP 1500
/* frames the time zone card stays at rest before its map starts loading (a quick look at the
 * other card and back costs nothing) */
#define ZONE_REST 40

/* ---- the player's best time on each course, kept in data_dir/records (a player with a
 * card, as the arcade has it): the console's YOUR RECORD (the card's
 * clV386CardData::getTimeAttack) and RECORD TIME (the machine's course record,
 * clTimeAttackRankingDataManager::getCourseRecord, 0 while no run has set one). On the iPad
 * the player is the machine's only one, so both are that best, 0 (dashes) until the course's
 * first goal. The attract loop's ranking fills the places no run has with its fresh ten at
 * 9'59"999 (menu.c). ---- */
#define RANKING_MAX_MS 3599999 /* (59'59"999: what the records files and the server keep) */

/* ---- The records files (the player's bests of a save, the machine ranking's runs) are kept in save_dir/records/, not as lines of text a text editor can change: each is packed
 * (zlib), then run through a stream that depends on a number of its own, with its length and a check of its contents in front. A file that has been changed, by hand or by a
 * bad copy, does not unpack, and is left out whole. This is to keep a time from being typed in, not a lock: the code is open, and a determined hand can make a file the same
 * way. The first start of this build reads the plain files of the builds before (save_dir/records<n> and save_dir/ranking) once and keeps them where they are, unused. ---- */
#define REC_KEY 0x5c3a91d7e2b84f16ULL
#define REC_MAX_BYTES (2L << 20)
#define REC_MAX_TEXT (4L << 20)
static const unsigned char MAGIC_RANK[4] = { 'S', 'R', 'K', 1 }; /* the machine ranking's runs: the own file and the ones that are shared */
static const unsigned char MAGIC_CARD[4] = { 'S', 'P', 'B', 1 }; /* a save's bests: its own, never merged */
#ifndef FURA_LITE
/* the same two for runs with a modded car's own gears: kinds of their own, so that no game before v1.8 takes them for the arcade's */
static const unsigned char MAGIC_RANK_OWN[4] = { 'F', 'R', 'G', 1 }, MAGIC_CARD_OWN[4] = { 'F', 'P', 'G', 1 };
#endif

static uint64_t rec_next(uint64_t *s) {
  *s ^= *s >> 12, *s ^= *s << 25, *s ^= *s >> 27;
  return *s * 0x2545F4914F6CDD1DULL;
}

static void rec_stream(uint32_t salt, unsigned char *p, size_t n) {
  uint64_t s = REC_KEY ^ (((uint64_t)salt << 29) | salt);
  uint64_t w = 0;
  if (!s) s = 1;
  for (size_t i = 0; i < n; ++i) {
    if ((i & 7) == 0) w = rec_next(&s);
    p[i] ^= (unsigned char)(w >> ((i & 7) * 8));
  }
}

static uint64_t rec_hash(const unsigned char *p, size_t n) {
  uint64_t h = 0xcbf29ce484222325ULL ^ REC_KEY;
  for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001b3ULL;
  return h;
}

/* text -> the file's bytes (the caller frees), NULL if it could not be made */
static unsigned char *rec_pack(const unsigned char magic[4], const char *text, size_t n, size_t *olen) {
  uLongf cl = compressBound((uLong)n);
  unsigned char *c = malloc(cl + 1), *out = NULL;
  if (!c) return NULL;
  if (compress2(c, &cl, (const Bytef *)text, (uLong)n, 9) != Z_OK) {
    free(c);
    return NULL;
  }
  size_t body = 12 + cl;
  out = malloc(4 + 4 + body);
  if (out) {
    static uint32_t bump;
    uint32_t salt = (uint32_t)time(NULL) * 2654435761u + (uint32_t)(uintptr_t)out + 40503u * ++bump;
    uint64_t chk = rec_hash((const unsigned char *)text, n);
    memcpy(out, magic, 4);
    for (int i = 0; i < 4; ++i) out[4 + i] = (unsigned char)(salt >> (8 * i));
    for (int i = 0; i < 4; ++i) out[8 + i] = (unsigned char)((uint32_t)n >> (8 * i));
    for (int i = 0; i < 8; ++i) out[12 + i] = (unsigned char)(chk >> (8 * i));
    memcpy(out + 20, c, cl);
    rec_stream(salt, out + 8, body);
    *olen = 8 + body;
  }
  free(c);
  return out;
}

/* a file's bytes -> its text (NUL-ended; the caller frees), NULL if it is not one or has been changed */
static char *rec_unpack(const unsigned char magic[4], const unsigned char *buf, size_t n, size_t *tlen) {
  if (n < 20 || memcmp(buf, magic, 4)) return NULL;
  uint32_t salt = 0;
  for (int i = 0; i < 4; ++i) salt |= (uint32_t)buf[4 + i] << (8 * i);
  unsigned char *body = malloc(n - 8);
  if (!body) return NULL;
  memcpy(body, buf + 8, n - 8);
  rec_stream(salt, body, n - 8);
  uint32_t len = 0;
  uint64_t chk = 0;
  for (int i = 0; i < 4; ++i) len |= (uint32_t)body[i] << (8 * i);
  for (int i = 0; i < 8; ++i) chk |= (uint64_t)body[4 + i] << (8 * i);
  char *text = NULL;
  if (len <= REC_MAX_TEXT && (text = malloc((size_t)len + 1)) != NULL) {
    uLongf dl = len;
    if (uncompress((Bytef *)text, &dl, body + 12, (uLong)(n - 20)) != Z_OK || dl != len || rec_hash((const unsigned char *)text, len) != chk) {
      free(text);
      text = NULL;
    } else {
      text[len] = 0;
      if (tlen) *tlen = len;
    }
  }
  free(body);
  return text;
}

/* a whole file (not past max bytes), the caller frees; NULL if there is none */
static unsigned char *rec_slurp(const char *path, long max, size_t *n) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  unsigned char *b = size >= 0 && size <= max ? malloc((size_t)size + 1) : NULL;
  if (b && fread(b, 1, (size_t)size, f) != (size_t)size) free(b), b = NULL;
  fclose(f);
  if (b) b[size] = 0, *n = (size_t)size;
  return b;
}

/* bytes to a file the whole way or not at all (written beside, then put in its place) */
static int rec_put(const char *path, const unsigned char *b, size_t n) {
  char tmp[1450];
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *f = fopen(tmp, "wb");
  if (!f) return 0;
  int bad = fwrite(b, 1, n, f) != n || fflush(f) != 0 || ferror(f);
  bad |= fclose(f) != 0;
  if (bad) {
    remove(tmp);
    return 0;
  }
#ifdef _WIN32
  remove(path);
#endif
  return rename(tmp, path) == 0;
}

static void records_mkdir(void) {
  char dir[1100];
  snprintf(dir, sizeof dir, "%s/records", G.save_dir);
#ifdef _WIN32
  _mkdir(dir);
#else
  mkdir(dir, 0755);
#endif
}

/* ---- the player's bests of a save: save_dir/records/card<n>.dat (save n's): a line with the player's best on each course (ms, 0 = none), then a line
 * "car <course> <pack> <ms>" for each car type's best on a course. Read once from the plain save_dir/records<n> of the builds before it, when there is no .dat yet. ---- */
int app_best_ms(int course) { return course >= 0 && course < CAR_COURSES ? G.bests[0].best_ms[course] : 0; }

static void card_path(char *p, size_t n, int board, int slot) { snprintf(p, n, "%s/records/%s%d.dat", G.save_dir, board ? "gears" : "card", slot); }
static const unsigned char *card_magic(int board) {
#ifndef FURA_LITE
  if (board) return MAGIC_CARD_OWN;
#endif
  (void)board;
  return MAGIC_CARD;
}

static void records_save(int board);
static void records_load_board(int board) {
  char path[1100];
  char *text = NULL;
  size_t n = 0;
  memset(&G.bests[board], 0, sizeof G.bests[board]);
  if (!G.menu.save_slot) return;
  card_path(path, sizeof path, board, G.menu.save_slot);
  unsigned char *b = rec_slurp(path, REC_MAX_BYTES, &n);
  if (b) {
    text = rec_unpack(card_magic(board), b, n, NULL);
    if (!text) fprintf(stderr, "records: %s could not be read (changed or damaged): the bests start over\n", path);
    free(b);
  } else if (!board) { /* (a save from before the folder: its plain file, once) */
    snprintf(path, sizeof path, "%s/records%d", G.save_dir, G.menu.save_slot);
    text = (char *)rec_slurp(path, REC_MAX_BYTES, &n);
  }
  if (!text) return;
  const char *p = text;
  int used = 0;
  for (int i = 0; i < CAR_CARDS; ++i) {
    int v = 0;
    if (sscanf(p, "%d%n", &v, &used) != 1) break;
    p += used;
    G.bests[board].best_ms[i] = v > 0 ? v : 0;
  }
  int course, pack, ms;
  while (G.bests[board].n_car_best < CAR_BEST_MAX && sscanf(p, " car %d %d %d%n", &course, &pack, &ms, &used) == 3) {
    p += used;
    if (course >= 0 && course < CAR_COURSES && ms > 0) {
      G.bests[board].car_best[G.bests[board].n_car_best].course = course;
      G.bests[board].car_best[G.bests[board].n_car_best].pack = pack;
      G.bests[board].car_best[G.bests[board].n_car_best++].ms = ms;
    }
  }
  /* the courses without a card (issue 73), after the car lines: "best <course> <ms>" (an older build stops before them and keeps the rest) */
  while (sscanf(p, " best %d %d%n", &course, &ms, &used) == 2) {
    p += used;
    if (course >= CAR_CARDS && course < CAR_COURSES && ms > 0) G.bests[board].best_ms[course] = ms;
  }
  free(text);
  if (!board && getenv("MT3DX_CARD_TEST")) { /* test: the bests as read, and the first course's best set to this many ms, kept (a second start reads it back) */
    const int tc = getenv("MT3DX_CARD_TEST_COURSE") ? atoi(getenv("MT3DX_CARD_TEST_COURSE")) : 0; /* (that course's instead: 12..14 the reverse ones) */
    if (tc >= 0 && tc < CAR_COURSES) {
      fprintf(stderr, "records: save %d: course %d best %d ms, %d car bests\n", G.menu.save_slot, tc, G.bests[board].best_ms[tc], G.bests[board].n_car_best);
      G.bests[board].best_ms[tc] = atoi(getenv("MT3DX_CARD_TEST"));
    }
    records_save(0);
  }
}

static void records_load(void) {
  for (int b = 0; b < MENU_RANK_BOARDS; ++b) records_load_board(b);
}

static void records_save(int board) {
  if (G.menu.lab_active) return; /* Experimental Lab is sandboxed: never overwrite real TA records */
  char path[1100], *text = malloc(64 * 1024);
  if (!G.menu.save_slot || !text) {
    free(text);
    return;
  }
  size_t len = 0;
  for (int i = 0; i < CAR_CARDS; ++i) len += (size_t)snprintf(text + len, 64 * 1024 - len, "%d%c", G.bests[board].best_ms[i], i + 1 < CAR_CARDS ? ' ' : '\n');
  for (int i = 0; i < G.bests[board].n_car_best && len < 64 * 1024 - 80; ++i)
    len += (size_t)snprintf(text + len, 64 * 1024 - len, "car %d %d %d\n", G.bests[board].car_best[i].course, G.bests[board].car_best[i].pack, G.bests[board].car_best[i].ms);
  for (int i = CAR_CARDS; i < CAR_COURSES; ++i) /* (the reverse courses' after the car lines: records_load) */
    if (G.bests[board].best_ms[i] > 0) len += (size_t)snprintf(text + len, 64 * 1024 - len, "best %d %d\n", i, G.bests[board].best_ms[i]);
  size_t olen = 0;
  unsigned char *out = rec_pack(card_magic(board), text, len, &olen);
  free(text);
  if (!out) return;
  records_mkdir();
  card_path(path, sizeof path, board, G.menu.save_slot);
  rec_put(path, out, olen);
  free(out);
}

/* The machine time attack ranking, in save_dir/records/: every file in the folder is a list of runs, whatever its name, and they are merged (a run in two files counts once) into the
 * ranking the game shows (30 a course, fastest first). The game writes its own runs to records/my-times.rec only; to share times, send that file (rename it as you like) and put the
 * files you are sent in the folder: they are read at the start and again within a few seconds of a change, with the game running. A line of the text inside is
 * "rank2 <course slot> <ms> <hp> <handling grade> <class> <name: 5 characters> <the car label, with " #n" past a first card of its model>", as the old save_dir/ranking has them,
 * which is read once, to start the folder's own file, and then left alone. A line this build cannot place (a car it has not, a number out of range) is left out, and a file that has
 * been changed, or is not one, is left out whole. Every save together, as the arcade keeps it for every card. */
static int car_by_label(const char *label, int *maker, int *car, int *slot);
#define REC_OWN "my-times.rec"
static const char *const REC_FILE[2] = { REC_OWN, "own-gears.rec" }; /* by board (menu.h MENU_RANK_BOARDS) */
static menu_rank_row OWN_ROW[MENU_RANK_BOARDS][MENU_RANK_COURSES][MENU_RANK_KEEP]; /* the runs made here: what my-times.rec keeps, whatever the others' files push out of the shown ranking */
static unsigned char OWN_N[MENU_RANK_BOARDS][MENU_RANK_COURSES];
/* my-times.rec's runs in a car this build has not (the Gemballa cars, made on a Japan build or the export build with them, issue 79): not shown, but
 * written back as they were, so that the file loses nothing when the same save folder goes back to the build that has them */
static char *OWN_KEPT;
static size_t OWN_KEPT_LEN;
static int OWN_KEPT_N;
static unsigned long REC_SIG; /* the folder as it was read (names, sizes, times) */
static int REC_FILES, REC_RUNS;

static int rank_same(const menu_rank_row *a, const menu_rank_row *b) {
  return a->ms == b->ms && a->maker == b->maker && a->car == b->car && a->hp == b->hp && a->grade == b->grade && a->cls == b->cls && !memcmp(a->name, b->name, sizeof a->name) && a->gears == b->gears && !strcmp(a->mod, b->mod);
}

static int rank_has(const menu_rank_row *t, int n, const menu_rank_row *r) {
  for (int i = 0; i < n; ++i)
    if (rank_same(&t[i], r)) return 1;
  return 0;
}

/* a run into the own list (sorted, 30 a course, a tie behind the older run): 1 if it is kept */
static int own_add(int board, int course, const menu_rank_row *row) {
  if (course < 0 || course >= MENU_RANK_COURSES) return 0;
  menu_rank_row *t = OWN_ROW[board][course];
  int n = OWN_N[board][course], at = 0;
  if (rank_has(t, n, row)) return 0;
  while (at < n && t[at].ms <= row->ms) at++;
  if (at >= MENU_RANK_KEEP) return 0;
  if (n < MENU_RANK_KEEP) n++;
  for (int i = n - 1; i > at; --i) t[i] = t[i - 1];
  t[at] = *row;
  OWN_N[board][course] = (unsigned char)n;
  return 1;
}

/* one line of a records file's text: 1 and the run, or 0. The own gears' board: "gears <course slot> <ms> <hp> <grade> <class> <name: 5> <gears> <the mod's name>" */
static int rank_parse(int board, const char *line, int *course_out, menu_rank_row *row) {
  int course, ms, hp, grade, nm[5], gears = 0;
  char label[220];
  int cls = 0; /* ("rank2" has the class after the grade; a "rank" line from before it, class N) */
  if (board) {
    if (sscanf(line, "gears %d %d %d %d %d %d %d %d %d %d %d %32[^\r\n]", &course, &ms, &hp, &grade, &cls, &nm[0], &nm[1], &nm[2], &nm[3], &nm[4], &gears, label) != 12 || gears < 1 || gears > 10) return 0;
  } else if (!(sscanf(line, "rank2 %d %d %d %d %d %d %d %d %d %d %219[^\n]", &course, &ms, &hp, &grade, &cls, &nm[0], &nm[1], &nm[2], &nm[3], &nm[4], label) == 11 ||
        sscanf(line, "rank %d %d %d %d %d %d %d %d %d %219[^\n]", &course, &ms, &hp, &grade, &nm[0], &nm[1], &nm[2], &nm[3], &nm[4], label) == 10))
    return 0;
  int mk = 0, c = 0, sl;
  char *cr = strchr(label, '\r');
  if (cr) *cr = 0;
  if (course < 0 || course >= MENU_RANK_COURSES || ms <= 0 || ms > 3599999 || (!board && !car_by_label(label, &mk, &c, &sl))) return 0;
  memset(row, 0, sizeof *row);
  row->ms = ms, row->maker = (signed char)mk, row->car = (signed char)c;
  if (board) row->gears = (signed char)gears, snprintf(row->mod, sizeof row->mod, "%.32s", label);
  row->hp = (short)(hp >= 0 && hp <= 3000 ? hp : 0);
  row->grade = (signed char)(grade >= 0 && grade < 5 ? grade : 2);
  row->cls = (signed char)(cls >= 0 && cls <= 46 ? cls : 0);
  for (int i = 0; i < 5; ++i) row->name[i] = (short)(nm[i] >= 0 && nm[i] < 256 ? nm[i] : -1);
  *course_out = course;
  return 1;
}

/* the lines of a text into the ranking shown (and, for the own file, into the own list): the runs it gave */
static int rank_add_text(int board, const char *text, int own) {
  int got = 0, lines = 0;
  char line[320];
  for (const char *p = text; *p && lines++ < 20000;) {
    const char *e = strchr(p, '\n');
    size_t len = e ? (size_t)(e - p) : strlen(p);
    if (len >= sizeof line) len = sizeof line - 1;
    memcpy(line, p, len), line[len] = 0;
    p = e ? e + 1 : p + strlen(p);
    int course;
    menu_rank_row row;
    if (!rank_parse(board, line, &course, &row)) {
      int c2, ms2;
      char *cr = strchr(line, '\r');
      if (cr) *cr = 0;
      if (own && !board && !strncmp(line, "rank", 4) && sscanf(line, "%*s %d %d", &c2, &ms2) == 2 && OWN_KEPT_N < 4000) { /* (a car this build has not: kept) */
        size_t l = strlen(line);
        char *k = realloc(OWN_KEPT, OWN_KEPT_LEN + l + 2);
        if (k) {
          OWN_KEPT = k;
          memcpy(OWN_KEPT + OWN_KEPT_LEN, line, l);
          OWN_KEPT_LEN += l;
          OWN_KEPT[OWN_KEPT_LEN++] = '\n';
          OWN_KEPT[OWN_KEPT_LEN] = 0;
          OWN_KEPT_N++;
        }
      }
      continue;
    }
    if (own) own_add(board, course, &row);
    if (!rank_has(G.menu.rank_row[board][course], G.menu.rank_n[board][course], &row)) menu_rank_add(&G.menu, board, course, &row);
    got++;
  }
  return got;
}

static const unsigned char *rank_magic(int board) {
#ifndef FURA_LITE
  if (board) return MAGIC_RANK_OWN;
#endif
  (void)board;
  return MAGIC_RANK;
}
/* a records file into its ranking: the runs it gave, -1 if it is not one (or has been changed), -2 if it is a save's bests (not a ranking file: left alone) */
static int rank_read_file(const char *path, int own) {
  size_t n = 0;
  unsigned char *b = rec_slurp(path, REC_MAX_BYTES, &n);
  if (!b) return -1;
  int board = 0;
  for (int k = 0; k < MENU_RANK_BOARDS; ++k)
    if (n >= 4 && !memcmp(b, card_magic(k), 4)) {
      free(b);
      return -2;
    }
#ifndef FURA_LITE
  board = n >= 4 && !memcmp(b, MAGIC_RANK_OWN, 4);
#endif
  char *text = rec_unpack(rank_magic(board), b, n, NULL);
  free(b);
  if (!text) return -1;
  int got = rank_add_text(board, text, own);
  free(text);
  return got;
}

/* the own runs, packed, into the folder's own file */
static int rank_write_own(int board) {
  size_t cap = (size_t)MENU_RANK_COURSES * MENU_RANK_KEEP * 320 + OWN_KEPT_LEN + 16, len = 0;
  char *text = malloc(cap);
  if (!text) return 0;
  text[0] = 0;
  if (OWN_KEPT_LEN && !board) memcpy(text, OWN_KEPT, OWN_KEPT_LEN), len = OWN_KEPT_LEN, text[len] = 0; /* (the runs in cars this build has not, as they were) */
  for (int course = 0; course < MENU_RANK_COURSES; ++course)
    for (int i = 0; i < OWN_N[board][course]; ++i) {
      const menu_rank_row *r = &OWN_ROW[board][course][i];
      if (board) len += (size_t)snprintf(text + len, cap - len, "gears %d %d %d %d %d %d %d %d %d %d %d %s\n", course, r->ms, r->hp, r->grade, r->cls, r->name[0], r->name[1], r->name[2], r->name[3], r->name[4], r->gears, r->mod);
      else len += (size_t)snprintf(text + len, cap - len, "rank2 %d %d %d %d %d %d %d %d %d %d %s\n", course, r->ms, r->hp, r->grade, r->cls, r->name[0], r->name[1], r->name[2], r->name[3],
                              r->name[4], CARDB_CARS[r->maker][r->car].label);
      if (len >= cap - 340) break;
    }
  size_t olen = 0;
  unsigned char *out = rec_pack(rank_magic(board), text, len, &olen);
  free(text);
  if (!out) return 0;
  records_mkdir();
  char path[1400];
  snprintf(path, sizeof path, "%s/records/%s", G.save_dir, REC_FILE[board]);
  int ok = rec_put(path, out, olen);
  free(out);
  return ok;
}

/* the folder's names, sizes and times as one number (0 for no folder) */
static unsigned long records_signature(int *files) {
  char dir[1100];
  snprintf(dir, sizeof dir, "%s/records", G.save_dir);
  DIR *d = opendir(dir);
  unsigned long sig = 1;
  *files = 0;
  if (!d) return 0;
  struct dirent *e;
  while ((e = readdir(d))) {
    char path[1400];
    struct stat st;
    size_t nl = strlen(e->d_name);
    if (e->d_name[0] == '.' || nl > 200 || (nl > 4 && !strcmp(e->d_name + nl - 4, ".tmp"))) continue;
    snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
    unsigned long h = 5381;
    for (const char *p = e->d_name; *p; ++p) h = h * 33 + (unsigned char)*p;
    sig += (h ^ ((unsigned long)st.st_size * 2654435761UL) ^ ((unsigned long)st.st_mtime * 40503UL));
    (*files)++;
  }
  closedir(d);
  return sig;
}

/* the ranking from the folder: the own file first (so a tie keeps the player's own run ahead), then the others'. The first time, the old save_dir/ranking becomes the own file. */
static void records_reload(void) {
  char dir[1100], path[1400];
  snprintf(dir, sizeof dir, "%s/records", G.save_dir);
  records_mkdir();
  memset(G.menu.rank_n, 0, sizeof G.menu.rank_n);
  memset(OWN_N, 0, sizeof OWN_N);
  free(OWN_KEPT), OWN_KEPT = NULL, OWN_KEPT_LEN = 0, OWN_KEPT_N = 0;
  int migrate = 0, runs = 0;
#ifndef FURA_LITE
  struct stat own_st;
  snprintf(path, sizeof path, "%s/%s", dir, REC_FILE[1]);
  if (stat(path, &own_st) == 0) {
    const int got = rank_read_file(path, 1);
    if (got < 0) fprintf(stderr, "records: %s could not be read (changed or damaged): its runs are not counted\n", path);
    else runs += got;
  }
#endif
  snprintf(path, sizeof path, "%s/" REC_OWN, dir);
  size_t n = 0;
  unsigned char *probe = rec_slurp(path, REC_MAX_BYTES, &n);
  if (probe) {
    free(probe);
    int got = rank_read_file(path, 1);
    if (got < 0) fprintf(stderr, "records: %s could not be read (changed or damaged): its runs are not counted\n", path);
    else runs += got;
  } else {
    char old[1100];
    snprintf(old, sizeof old, "%s/ranking", G.save_dir);
    char *text = (char *)rec_slurp(old, REC_MAX_BYTES, &n); /* (the plain file of the builds before: read once, and left as it is) */
    if (text) {
      int got = rank_add_text(0, text, 1);
      free(text);
      runs += got;
      migrate = got > 0;
    }
  }
  DIR *d = opendir(dir);
  struct dirent *e;
  while (d && (e = readdir(d))) {
    struct stat st;
    size_t nl = strlen(e->d_name);
    if (e->d_name[0] == '.' || nl > 200 || !strcmp(e->d_name, REC_OWN) || !strcmp(e->d_name, REC_FILE[1]) || (nl > 4 && !strcmp(e->d_name + nl - 4, ".tmp"))) continue;
    snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
    int got = rank_read_file(path, 0);
    if (got == -2) continue;
    if (got < 0) {
      fprintf(stderr, "records: %s: not a records file, or changed since it was made: left out\n", e->d_name);
      continue;
    }
    runs += got;
    fprintf(stderr, "records: %s: %d runs\n", e->d_name, got);
  }
  if (d) closedir(d);
  if (migrate && rank_write_own(0)) fprintf(stderr, "records: the old ranking file is now %s/" REC_OWN "\n", dir);
  REC_SIG = records_signature(&REC_FILES);
  REC_RUNS = runs;
  int shown = 0;
  for (int b = 0; b < MENU_RANK_BOARDS; ++b)
    for (int c = 0; c < MENU_RANK_COURSES; ++c) shown += G.menu.rank_n[b][c];
  fprintf(stderr, "records: %d file(s) in %s, %d runs read, %d shown\n", REC_FILES, dir, runs, shown);
}

static void ranking_save(int board);
static void ranking_load(void) {
  records_reload();
  if (getenv("MT3DX_RANK_TEST")) { /* test: a run of this many ms on course 0 as a run of the player's, through the code a finished run takes */
    int mk = -1, c = -1, sl;
    const char *want = getenv("MT3DX_RANK_TEST_CAR"); /* (the run's car: the first whose name has this text; the Supra by default) */
    for (int m2 = 0; want && m2 < CARDB_ALL && mk < 0; ++m2)
      for (int c2 = 0; c2 < CARDB_NCARS[m2]; ++c2)
        if (strstr(CARDB_CARS[m2][c2].label, want)) { mk = m2, c = c2; break; }
    if (mk >= 0 || car_by_label("TOYOTA SUPRA RZ [JZA80]", &mk, &c, &sl)) {
      menu_rank_row row = { atoi(getenv("MT3DX_RANK_TEST")), { 65, 66, 67, 68, 69 }, (signed char)mk, (signed char)c, 700, 1, 0 };
      int slot = getenv("MT3DX_RANK_TEST_SLOT") ? atoi(getenv("MT3DX_RANK_TEST_SLOT")) : 0; /* (that ranking slot's instead: 15 the port's Hakone Outbound) */
      if (slot < 0 || slot >= MENU_RANK_COURSES) slot = 0;
      int shown = menu_rank_add(&G.menu, 0, slot, &row), kept = own_add(0, slot, &row);
      fprintf(stderr, "records: test run %d ms: place %d, own %d\n", row.ms, shown, kept);
      if (shown || kept) ranking_save(0);
    }
  }
}

/* the folder changed (a file put in, taken out, renamed or sent again) with the game running: read again, in the menus, at most every 2 s */
static void records_poll(void) {
  static time_t last;
  time_t now = time(NULL);
  if (now - last < 2) return;
  last = now;
  int files;
  unsigned long sig = records_signature(&files);
  if (sig != REC_SIG) records_reload();
}

static void ranking_save(int board) {
  rank_write_own(board);
  REC_SIG = records_signature(&REC_FILES); /* (what the game wrote is not a change to read) */
}

static void records_show(int course) {
  const int board = G.car.own_gears != 0;
  float best = (float)G.bests[board].best_ms[course] * 0.001f;
  int slot = car_course_ta_slot(course), top = slot >= 0 ? menu_rank_best(&G.menu, board, slot) : 0;
  hud_set_records(top ? (float)top * 0.001f : best, best); /* (the course's record: the machine's fastest run, else the player's) */
}

/* A run reached the goal: clTaResult's figures (the records as they stand after it), and a
 * new best kept. The course's record is the player's best, as on the console; the run's
 * place counts the ranking's fresh top ten (all 9'59"999, menu.c) too. */
/* (keep 0: the result as it compares, nothing kept: a run with the traffic on) */
static void records_goal(int course, const car_race *race, menu_result *res, int keep) {
  int ms = (int)(race->total * 1000.0f); /* as nsTaData::setTime7 shows it */
  if (ms <= 0) ms = 1;
#ifdef WMMT_EGL
  if (getenv("WMMT_TA_FAKE_MS")) ms = atoi(getenv("WMMT_TA_FAKE_MS")); /* test: this finishing time */
#endif
  const int board = G.car.own_gears != 0; /* (a modded car's own gears: records of their own, not the server's either) */
  int best = G.bests[board].best_ms[course];
  int slot = car_course_ta_slot(course), top = slot >= 0 ? menu_rank_best(&G.menu, board, slot) : best; /* (the machine's fastest) */
  int faster = 0; /* kept runs ahead of this one */
  const menu_rank_row *shown_rows = NULL;
  const int n_shown = slot >= 0 ? menu_rank_view(&G.menu, board, slot, &shown_rows) : 0; /* (the server's while online) */
  for (int i = 0; i < n_shown; ++i) faster += shown_rows[i].ms < ms;
  int k = 0;
  const int rec_pack = board ? cardlc_key(G.race_pack - CARDLC_PACK0) : cardb_base_pack(G.race_pack); /* (a story rival's own car has its standard one's records: it drives the same, and its model's number is the build's own) */
  while (k < G.bests[board].n_car_best && (G.bests[board].car_best[k].course != course || G.bests[board].car_best[k].pack != rec_pack)) k++;
  int car = k < G.bests[board].n_car_best ? G.bests[board].car_best[k].ms : 0;
  memset(res, 0, sizeof *res);
  res->new_course = !top || ms < top;
  res->new_car = !car || ms < car;
  res->new_personal = !best || ms < best;
  /* (the run's own time as it is, the kept ones a hair over their ms so they show as such) */
  res->course_record = res->new_course ? race->total : ((float)top + 0.5f) * 0.001f;
  res->car_record = res->new_car ? race->total : ((float)car + 0.5f) * 0.001f;
  res->personal = res->new_personal ? race->total : ((float)best + 0.5f) * 0.001f;
  /* the sections the course has (menu_g_finish_ta_section_1 shows four) */
  for (int i = 0; i < race->sections && i < MENU_SECTIONS; ++i)
    res->section[i] = (i + 1 < race->sections ? race->split[i + 1] : race->total) - race->split[i];
  res->total = race->total;
  res->top_speed = (int)G.top_kmh;
  /* its place: behind the player's best if that is faster (the kept runs of any time, the long Tokyo and Kanagawa ones past 9'59"999 too) */
  res->rank = 1 + (slot >= 0 ? faster : best && best < ms);
  if (!keep) {
    res->new_course = res->new_car = res->new_personal = 0;
    res->course_record = top ? ((float)top + 0.5f) * 0.001f : 0.0f;
    res->personal = best ? ((float)best + 0.5f) * 0.001f : 0.0f;
    res->car_record = car ? ((float)car + 0.5f) * 0.001f : 0.0f;
    return;
  }
  if (res->new_personal) G.bests[board].best_ms[course] = ms;
  if (res->new_car) {
    if (k == G.bests[board].n_car_best && k < CAR_BEST_MAX) {
      G.bests[board].car_best[k].course = course;
      G.bests[board].car_best[k].pack = rec_pack;
      G.bests[board].n_car_best++;
    }
    if (k < G.bests[board].n_car_best) G.bests[board].car_best[k].ms = ms;
  }
  if (res->new_personal || res->new_car) records_save(board);
  /* the run into the machine's ranking (any run, not only a best: the ranking is of every run, up to the 30 fastest) */
  if (slot >= 0 && ms <= RANKING_MAX_MS) {
    int told_mk = G.menu.maker, told_car = G.menu.car; /* (a car pack's: as its base car) */
    cardlc_told(&told_mk, &told_car);
    menu_rank_row row = { ms, { 0 }, (signed char)told_mk, (signed char)told_car, 0, 2 };
    int power, handling;
    menu_tune(&G.menu, &power, &handling);
    row.hp = (short)car_tune_hp(CARDB_CARS[G.menu.maker][G.menu.car].hp, power);
    row.grade = (signed char)car_tune_grade(power, handling);
    row.cls = G.menu.class_car[G.menu.maker][menu_slot(&G.menu)];
    memcpy(row.name, G.menu.name, sizeof row.name);
    if (board) {
      row.maker = row.car = 0, row.gears = (signed char)G.car.own_gears;
      cardlc_row_name(G.race_pack - CARDLC_PACK0, row.mod, sizeof row.mod);
    }
    int shown = menu_rank_add(&G.menu, board, slot, &row), kept = own_add(board, slot, &row);
    if (shown || kept) ranking_save(board);
    /* and to the server's ranking while the online services are on (not with a car pack's car) */
    char tok[65];
    if (!cardb_is_custom(G.menu.maker) && MENU_SRV_TA(&G.menu) && !MENU_GATED(&G.menu, MENU_OFF_TA) && G.menu.srv.list[G.menu.srv.sel].url[0] && app_card_token(G.menu.own_sel, tok)) {
      tarank_run tr;
      memset(&tr, 0, sizeof tr);
      tr.course = course, tr.ms = ms, tr.top_kmh = res->top_speed;
      for (int i = 0; i < race->sections && i < MENU_SECTIONS && i < 8; ++i) tr.sections[tr.n_sections++] = (int)(res->section[i] * 1000.0f + 0.5f);
      int sum = 0;
      for (int i = 0; i < tr.n_sections; ++i) sum += tr.sections[i];
      if (tr.n_sections) tr.sections[tr.n_sections - 1] += ms - sum; /* (the rounding's ms on the last: they add up to the time) */
      for (int i = 0; i < tr.n_sections; ++i)
        if (tr.sections[i] < 0) tr.n_sections = 0; /* (sections that don't make sense: none sent) */
      fprintf(stderr, "ta ranking: sending %d ms on course %d, %d sections\n", ms, course, tr.n_sections);
      memcpy(tr.name, G.menu.name, sizeof tr.name);
      tr.maker = G.menu.maker + CARDB_MAKER0, tr.car = G.menu.car, tr.color = G.menu.color; /* (the server's makers are the arcade's: cardb_wire) */
      tr.power = power, tr.handling = handling, tr.cls = row.cls;
      tr.run = car_ta_run(&tr.run_len); /* (the run as it stands at the goal: a ghost of this time) */
      if (tr.run && !car_run_ok(tr.run, tr.run_len)) tr.run = NULL, tr.run_len = 0;
      fprintf(stderr, "ta ranking: the run %s (%u bytes)\n", tr.run ? "goes with it" : "is not there", (unsigned)tr.run_len);
      tarank_submit(&tr, tok);
    }
  }
}

/* ---- the titles (clWorkSpace::judgeTitle, src/title.h): the card as its getters read it,
 * taken as the race starts and again once its results are in; the race's new titles go to
 * the title select on the way back (menu_title_due) ---- */
static double title_odo(void) {
  return G.menu.own_sel >= 0 && G.menu.own_sel < G.menu.n_own ? G.menu.own[G.menu.own_sel].odo : 0.0;
}

static void title_card_now(title_card *c) {
  const menu_state *m = &G.menu;
  int mk = m->maker, sl = menu_slot(m);
  memset(c, 0, sizeof *c);
  c->power = m->st_power[mk][sl];
  c->handling = m->st_handling[mk][sl];
  c->st_div = m->st_div;
  c->st_bits = m->st_bits;
  int bits = 0;
  for (int i = 0; i < 20; ++i) bits += m->st_bits >> i & 1;
  c->st_wins = 20 * m->st_div + bits; /* getStoryClearCount: the episodes cleared */
  c->st_streak = m->st_streak_car[mk][sl];
  for (int k = 0; k < G.bests[0].n_car_best; ++k) {
    int slot = car_course_ta_slot(G.bests[0].car_best[k].course);
    if (G.bests[0].car_best[k].pack == cardb_base_pack(G.race_pack) && slot >= 0 && slot < TITLE_TA_SLOTS) c->ta_ms[slot] = G.bests[0].car_best[k].ms; /* (the arcade's titles: its 15) */
  }
  memcpy(c->ten, m->ten_result, sizeof c->ten);
  c->vs_wins = m->vs_wins_car[mk][sl];
}

/* the race over (its results on the card): judge it, the new titles due */
static void title_race_over(int mode, int won, const car_race *race, int course, int ta_top) {
  menu_state *m = &G.menu;
  title_play p;
  memset(&p, 0, sizeof p);
  p.mode = mode;
  p.model = title_model(m->maker, m->car, m->color);
  p.odo_m = title_odo();
  p.race_m = p.odo_m - G.title_odo0;
  time_t now = time(NULL);
  struct tm tm = *localtime(&now);
  p.year = tm.tm_year + 1900, p.month = tm.tm_mon + 1, p.day = tm.tm_mday;
  p.hour = tm.tm_hour, p.minute = tm.tm_min, p.second = tm.tm_sec;
  p.name = m->name;
  p.plays = m->plays++;
  menu_card_play(m); /* (a play of the card: the special colours it has won) */
  p.won = won;
  p.pre = G.title_pre;
  title_card_now(&p.now);
  p.story_sel = m->story_sel;
  p.ta_slot = car_course_ta_slot(course);
  p.ta_time = race->total;
  p.ta_top = ta_top;
  p.ten_course = menu_ten_course(m);
  p.ten_level = m->ten_level;
  if (mode == TITLE_VS)
    for (int k = 0; k < m->vs.match_n && k < MENU_VS_PLAYERS; ++k) {
      if (k == m->vs.match_me || p.vs_n >= 3) continue;
      p.vs_model[p.vs_n++] = title_model(m->vs.match[k].maker, m->vs.match[k].car, m->vs.match[k].color);
    }
  p.log = race->title_log_on ? race->title_log : NULL;
  if (mode == TITLE_GHOST) { /* (the card's ghost battle wins, this race's counted: ghost_submit_step judges after the store has it) */
    int own = menu_own_find(m, m->maker, m->car, menu_slot_dup(m, m->maker, menu_slot(m)));
    if (own >= 0) {
      unsigned id[2];
      ghost_stats st;
      menu_own_id(&m->own[own], id);
      ghost_card_stats(id, &st);
      p.gh_wins = st.wins;
    }
  }
  int got[3];
  int n = title_judge(&p, menu_title(m), got);
  fprintf(stderr, "titles: mode %d, %d new (%d %d %d)\n", mode, n, got[0], got[1], got[2]);
  menu_title_due(m, got);
}

/* ---- save_dir/garage<n> (save n's): the car setting screen's choices (menu_state), a line "gearbox <0 AT,
 * 1 MT>", then "tune <0 stock, 1 full> <full tune's power> <car>" for each car of the car
 * select (by its label, src/cardb.h), and "sttune <power> <handling> <gauge> <car>", the
 * story's tune and points; "own <colour> <registered (time_t)> <mileage (m)> <car>" for each
 * of the save's cars, with "cstory <divisions> <episode bits> <car>", "cten <course>
 * <medal of each level> <car>", "cclass <class 0..46> <car>" and "ctitle <title> <story wins in
 * a row> <versus wins> <car>", its story and 10-in-a-row
 * results and class (a garage from before the
 * cars kept them once, as "story_div", "story_bits" and "ten <course> <medals>") ---- */
/* A card's line names its model by label; a second card of a model has " #<n>" after it (n the dup, 1..MENU_DUPS-1), a first
 * and every older save's none. *slot is the card's slot in menu_state's per-car arrays. */
static int car_by_label(const char *label, int *maker, int *car, int *slot) {
  char buf[200];
  snprintf(buf, sizeof buf, "%s", label);
  int dup = 0;
  char *h = strrchr(buf, '#');
  if (h && h > buf && h[-1] == ' ' && h[1] >= '0' && h[1] <= '9') {
    dup = atoi(h + 1);
    h[-1] = 0;
  }
  if (dup < 0 || dup >= MENU_DUPS) return 0;
  for (int pass = 0; pass < 2; ++pass) {
    const char *want = buf;
    if (pass) { /* (the other build's name for it: a garage moved between the Japan and the export build, issue 79) */
      want = NULL;
      for (int i = 0; i < CARDB_NALIAS && !want; ++i)
        if (same_name(CARDB_ALIAS[i][0], buf)) want = CARDB_ALIAS[i][1];
      if (!want) break;
    }
    for (int mk = 0; mk < CARDB_ALL; ++mk)
      for (int c = 0; c < CARDB_NCARS[mk]; ++c)
        if (same_name(CARDB_CARS[mk][c].label, want)) {
          *maker = mk, *car = c, *slot = menu_car_slot(&G.menu, mk, c, dup);
          return 1;
        }
  }
  return 0;
}

/* the label of a card's lines: its model's, with " #<dup>" past the first */
static const char *card_label(const menu_own *o, char *buf, size_t n) {
  const char *l = CARDB_CARS[o->maker][o->car].label;
  if (o->dup > 0) snprintf(buf, n, "%s #%d", l, o->dup);
  else snprintf(buf, n, "%s", l);
  return buf;
}

/* A garage from before the cars: its cars are those tuned or dressed up (in their first
 * colour), the one dressed up most (else the first) taking the story and 10-in-a-row
 * results it kept for all of them. */
static void garage_adopt_cars(int legacy) {
  int best = -1, best_score = -1;
  for (int mk = 0; mk < CARDB_ALL; ++mk)
    for (int c = 0; c < CARDB_NCARS[mk] && !cardb_is_custom(mk); ++c) { /* (no garage that old has a modded car) */
      const menu_state *m = &G.menu;
      int used = m->tune_full[mk][c] || m->st_power[mk][c] || m->st_handling[mk][c] || m->st_gauge[mk][c] ||
                 m->dress_lv[mk][c] || m->aero[mk][c] || m->mirror[mk][c] || m->wing[mk][c] || m->bonnet[mk][c] ||
                 m->wheel[mk][c] || m->neon[mk][c] || m->vinyl[mk][c];
      if (!used || G.menu.n_own >= MENU_OWN_MAX) continue;
      int score = 4 * m->dress_lv[mk][c] + m->st_power[mk][c] + m->st_handling[mk][c] + m->st_gauge[mk][c];
      if (score > best_score) best_score = score, best = G.menu.n_own;
      G.menu.own[G.menu.n_own++] = (menu_own){ (signed char)mk, (short)c, 0, (long long)time(NULL), 0 };
    }
  if (best >= 0 && legacy) {
    int mk = G.menu.own[best].maker, c = G.menu.own[best].car;
    G.menu.st_div_car[mk][c] = G.menu.st_div;
    G.menu.st_bits_car[mk][c] = G.menu.st_bits;
    memcpy(G.menu.ten_car[mk][c], G.menu.ten_result, sizeof G.menu.ten_result);
  }
  fprintf(stderr, "garage from before the cars: %d cars\n", G.menu.n_own);
}

/* The OPTION screen's choices (the SAVE DATA screen's gear key too, before any save is
 * chosen): save_dir/option, the same for every save; a save's garage keeps them only for a
 * port from before. */
/* save_dir/option's value k (0..12, as options_save writes them), or def: what render_hq
 * (the ANTI-ALIASING) and the first map (the HD TEXTURES) take before the menus have the
 * screen's options */
static int options_peek(int k, int def) {
  char path[1100];
  snprintf(path, sizeof path, "%s/option", G.save_dir);
  FILE *f = fopen(path, "r");
  int v[13], n = f ? fscanf(f, "option %d %d %d %d %d %d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4],
                            &v[5], &v[6], &v[7], &v[8], &v[9], &v[10], &v[11], &v[12]) : 0;
  if (f) fclose(f);
  return n > k ? v[k] : def;
}

/* the macOS player's BACKGROUND LOADING (the loading thread), read before the game starts: dir/option's "loader" line, on if there is none */
int app_loader_pref(const char *dir) {
  char path[1100], line[512];
  int on = 1;
  snprintf(path, sizeof path, "%s/option", dir);
  FILE *f = fopen(path, "r");
  if (!f) return 1;
  while (fgets(line, sizeof line, f)) {
    int v;
    if (sscanf(line, "loader %d", &v) == 1) on = v != 0;
  }
  fclose(f);
  return on;
}

/* the Windows player's GRAPHICS API, FRAME PACING and FRAME TIMING LOG, read before the game starts: dir/option's "pcgfx" line, the defaults
 * (Vulkan, auto, off) if there is none */
void app_pc_pref(const char *dir, int out[3]) {
  char path[1100], line[512];
  out[0] = MENU_PC_API_VULKAN, out[1] = MENU_PC_PACE_AUTO, out[2] = 0;
  snprintf(path, sizeof path, "%s/option", dir);
  FILE *f = fopen(path, "r");
  if (!f) return;
  while (fgets(line, sizeof line, f)) {
    int v[3];
    if (sscanf(line, "pcgfx %d %d %d", &v[0], &v[1], &v[2]) == 3) {
      out[0] = v[0] >= 0 && v[0] < MENU_PC_APIS ? v[0] : MENU_PC_API_VULKAN;
      out[1] = v[1] >= 0 && v[1] < MENU_PC_PACES ? v[1] : MENU_PC_PACE_AUTO;
      out[2] = v[2] != 0;
    }
  }
  fclose(f);
}

/* save_dir/option's "gfx2" line (ANTI-ALIASING 0 off, 1 2X, 2 4X; the RESOLUTION SCALE step), or the defaults of a file without it: 2X, full size (the 4X of the older option line counts) */
static void options_peek_gfx2(int *aa, int *rs) {
  char path[1100], line[512];
  *aa = options_peek(12, 0) ? 2 : 1, *rs = 6;
  snprintf(path, sizeof path, "%s/option", G.save_dir);
  FILE *f = fopen(path, "r");
  if (!f) return;
  while (fgets(line, sizeof line, f)) {
    int a, r;
    if (sscanf(line, "gfx2 %d %d", &a, &r) == 2) {
      if (a >= 0 && a <= 2) *aa = a;
      if (r >= 0 && r <= 6) *rs = r;
    }
  }
  fclose(f);
}

/* The OPTION screen's graphics switches to the renderer (Android, render_hq on): the bloom,
 * the SSAO (its targets made the first time it is on), the last frame's reflections (the
 * paint's, the wet road's), the maps' HD packs (the map and its extras opened again at the
 * next menu frame); the wet road's strength is the race's (G.rp.wet) */
static void hq_apply(void) {
  if (!G.hq_on) return;
  render_hq_scale(MENU_RSCALE[G.menu.rscale >= 0 && G.menu.rscale <= 6 ? G.menu.rscale : 6]);
  int bloom = G.menu.bloom_on, ssao = G.menu.ssao_on, env = (G.menu.over_on ? 1 : 0) | (G.menu.wet_on ? 2 : 0);
  if (ssao && !G.hq_ssao_made) render_ssao(1.0f), G.hq_ssao_made = 1;
  if (bloom != G.hq_bloom || ssao != G.hq_ssao || env != G.hq_env) {
    render_hq_options(bloom, ssao, env & 1, env >> 1);
    G.hq_bloom = bloom, G.hq_ssao = ssao, G.hq_env = env;
  }
  if (G.gov_off != !G.menu.dyn_res) { /* (off: back to what the settings ask, and no steps from there; a GPU lost before keeps its level) */
    G.gov_off = !G.menu.dyn_res;
    G.gov_frames = G.gov_slow = G.gov_since_up = 0;
    fprintf(stderr, "render_hq: dynamic resolution %s\n", G.gov_off ? "off" : "on");
  }
  if ((G.gov_off || G.gov_mali) != G.gov_fx && !G.gov_fixed) { /* (the size as asked, and the steps give up effects alone; back to level 0) */
    G.gov_fx = G.gov_off || G.gov_mali;
    G.gov_level = G.gov_floor = render_hq_fixed(G.gov_fx);
    memset(G.gov_keep, 0, sizeof G.gov_keep);
    G.gov_frames = G.gov_slow = G.gov_since_up = 0;
    fprintf(stderr, "render_hq: frame rate steps %s\n", G.gov_fx ? "give up effects alone" : "lower the size too");
  }
  if (G.menu.hd_tex != G.hd_maps) {
    G.hd_maps = G.menu.hd_tex;
    G.hd_reload = 1, G.extras_city = -1; /* (menu_frame opens them again) */
  }
}

static int options_load(void) {
  char path[1100];
  snprintf(path, sizeof path, "%s/option", G.save_dir);
  FILE *f = fopen(path, "r");
  if (!f) return 0;
  int a, b, c, d = 0, e = 0, ao = 0, bm = 1, hq[6] = { 1, 0, 0, 0, 1, 0 }, hires = 0;
  int n = fscanf(f, "option %d %d %d %d %d %d %d %d %d %d %d %d %d %d", &a, &b, &c, &d, &e, &ao, &bm, &hq[0], &hq[1],
                 &hq[2], &hq[3], &hq[4], &hq[5], &hires);
  /* the KEY LAYOUT's groups (menu.c MENU_LAYOUT): size percent and move, a second line */
  int lay[9];
  if (n >= 3 && fscanf(f, " keys %d %d %d %d %d %d %d %d %d", &lay[0], &lay[1], &lay[2], &lay[3], &lay[4], &lay[5], &lay[6],
                       &lay[7], &lay[8]) == 9)
    for (int g = 0; g < 3; ++g) {
      int k = lay[g * 3];
      G.menu.key_k[g] = k < 60 ? 60 : k > 160 ? 160 : k;
      G.menu.key_dx[g] = lay[g * 3 + 1] < -2000 || lay[g * 3 + 1] > 2000 ? 0 : lay[g * 3 + 1];
      G.menu.key_dy[g] = lay[g * 3 + 2] < -2000 || lay[g * 3 + 2] > 2000 ? 0 : lay[g * 3 + 2];
    }
  /* the testers' story switch (menu.h story_test), a third line */
  int test = 0, traffic = 0;
  if (n >= 3 && fscanf(f, " test %d", &test) == 1) G.menu.story_test = test >= 0 && test <= 10 ? test : 0; /* (the testers' switch, no key any more: "test N" in the options file, or MT3DX_STORY_TEST) */
  if (n >= 3 && fscanf(f, " traffic %d", &traffic) == 1) G.menu.ta_traffic = traffic != 0;
  int ro = 0, fp = 0; /* the HUD options (the readout off) */
  if (n >= 3 && fscanf(f, " hud %d %d", &ro, &fp) == 2) G.menu.readout_on = ro != 0, G.menu.fps_on = fp < 0 ? 0 : fp > 2 ? 2 : fp;
  int beep = 1, mip = 2;
  if (n >= 3 && fscanf(f, " beep %d", &beep) == 1) G.menu.ten_beep = beep != 0;
  if (n >= 3 && fscanf(f, " mip %d", &mip) == 1) G.menu.mip = mip < 0 ? 0 : mip > 3 ? 3 : mip;
  int vol[4];
  if (n >= 3 && fscanf(f, " volume %d %d %d %d", &vol[0], &vol[1], &vol[2], &vol[3]) == 4)
    for (int i = 0; i < 4; ++i) G.menu.vol[i] = vol[i] < 0 ? 0 : vol[i] > 10 ? 10 : vol[i];
  int ph = 0; /* (the physics panel: a line of its own at the end, so a file from before it still reads, and an older build still finds its volume line) */
  if (n >= 3 && fscanf(f, " phys %d", &ph) == 1) G.menu.phys_on = ph != 0;
  int fl[3] = { 1, 10, 5 }; /* (the steering filter, after it too; its numbers in half steps: "filter3", older forms are not read so the new defaults hold) */
  if (n >= 3 && fscanf(f, " filter3 %d %d %d", &fl[0], &fl[1], &fl[2]) == 3) {
    G.menu.filter_on = fl[0] != 0;
    G.menu.filter_smooth = fl[1] < 0 ? 0 : fl[1] > 20 ? 20 : fl[1];
    G.menu.filter_counter = fl[2] < 0 ? 0 : fl[2] > 20 ? 20 : fl[2];
  }
  int rm[4]; /* (the controller vibration, the last line: tenths, overall / wall hits / expansion joints / tyre slip; a file from before it keeps the defaults) */
  if (n >= 3 && fscanf(f, " rumble4 %d %d %d %d", &rm[0], &rm[1], &rm[2], &rm[3]) == 4)
    for (int i = 0; i < 4; ++i) G.menu.rum[i] = rm[i] < 0 ? 0 : rm[i] > 10 ? 10 : rm[i];
  int win = 0; /* (the PC player's window mode, after it: 0 windowed, 1 fullscreen) */
  if (n >= 3 && fscanf(f, " window %d", &win) == 1) G.menu.fullscreen = win != 0;
  int bs = 10; /* (the buttons' steering speed, after it: 1..10) */
  if (n >= 3 && fscanf(f, " btnsteer %d", &bs) == 1) G.menu.btn_steer = bs < 1 ? 1 : bs > 10 ? 10 : bs;
  int eb[2]; /* (the engine and turbo balance, the very last line: tenths of 200%) */
  if (n >= 3 && fscanf(f, " balance %d %d", &eb[0], &eb[1]) == 2)
    for (int i = 0; i < 2; ++i) G.menu.vol[4 + i] = eb[i] < 0 ? 0 : eb[i] > 10 ? 10 : eb[i];
  int ml = 1; /* (the mileage tally on or skipped, the very last line) */
  if (n >= 3 && fscanf(f, " milage %d", &ml) == 1) G.menu.milage_on = ml != 0;
  int bl = 0; /* (the PC player's black level, the very last line) */
  if (n >= 3 && fscanf(f, " black %d", &bl) == 1) G.menu.black_lv = bl < 0 ? 0 : bl > 10 ? 10 : bl;
  int va = 0; /* (the versus lobby's AUTO READY, after it) */
  if (n >= 3 && fscanf(f, " vsauto %d", &va) == 1) G.menu.vs.auto_ready = va != 0;
  int no[2] = { 1, 1 }; /* (PING ON THE HUD, DETAILED NET LOG, both on by default: after it) */
  if (n >= 3 && fscanf(f, " netopt %d %d", &no[0], &no[1]) == 2) G.menu.net_ping = no[0] != 0, G.menu.net_log = no[1] != 0;
  int cs = 10; /* (the camera shake, after it) */
  if (n >= 3 && fscanf(f, " camshake %d", &cs) == 1) G.menu.cam_shake = cs < 0 ? 0 : cs > 10 ? 10 : cs;
  int hl[21]; /* (the consoles' layout, after it: size percent, then move x and y, of each of the seven) */
  if (n >= 3 && fscanf(f, " hudel %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", &hl[0], &hl[1], &hl[2], &hl[3], &hl[4], &hl[5], &hl[6], &hl[7], &hl[8], &hl[9], &hl[10], &hl[11],
                       &hl[12], &hl[13], &hl[14], &hl[15], &hl[16], &hl[17], &hl[18], &hl[19], &hl[20]) == 21)
    for (int e = 0; e < 7; ++e) {
      int k = hl[e * 3];
      G.menu.el_k[e] = k < 50 ? 50 : k > 200 ? 200 : k;
      G.menu.el_dx[e] = hl[e * 3 + 1] < -2000 || hl[e * 3 + 1] > 2000 ? 0 : hl[e * 3 + 1];
      G.menu.el_dy[e] = hl[e * 3 + 2] < -2000 || hl[e * 3 + 2] > 2000 ? 0 : hl[e * 3 + 2];
    }
  int k2[6]; /* (the shift up and down keys' layout, after it: size percent, then move x and y, of each; a file from before has them moving with the pedals, as they did) */
  int have_k2 = n >= 3 && fscanf(f, " keys2 %d %d %d %d %d %d", &k2[0], &k2[1], &k2[2], &k2[3], &k2[4], &k2[5]) == 6;
  for (int g = 3; g < HUD_KEY_GROUPS; ++g) {
    int k = have_k2 ? k2[(g - 3) * 3] : G.menu.key_k[HUD_KEYS_RIGHT];
    int dx = have_k2 ? k2[(g - 3) * 3 + 1] : G.menu.key_dx[HUD_KEYS_RIGHT], dy = have_k2 ? k2[(g - 3) * 3 + 2] : G.menu.key_dy[HUD_KEYS_RIGHT];
    G.menu.key_k[g] = k < 60 ? 60 : k > 160 ? 160 : k;
    G.menu.key_dx[g] = dx < -2000 || dx > 2000 ? 0 : dx;
    G.menu.key_dy[g] = dy < -2000 || dy > 2000 ? 0 : dy;
  }
  int fl60 = 0; /* (Android's 60 FPS LOCK, the last line; a file from before it keeps it off) */
  if (n >= 3 && fscanf(f, " lock60 %d", &fl60) == 1) G.menu.lock60 = fl60 != 0;
  int sm = 1; /* (SMOOTH MOTION, after it: on unless the file says off) */
  if (n >= 3 && fscanf(f, " smooth %d", &sm) == 1) G.menu.smooth_on = sm != 0;
  int ta = 10; /* (the touch controls' BUTTON OPACITY, after it: solid unless the file says less) */
  if (n >= 3 && fscanf(f, " touchalpha %d", &ta) == 1) G.menu.key_alpha = ta < 1 ? 1 : ta > 10 ? 10 : ta;
  int ld = 1; /* (BACKGROUND LOADING, the macOS player's: on unless the file says off; read after gfx2 below) */
  int g2[2] = { -1, 6 }; /* (ANTI-ALIASING's three steps and the RESOLUTION SCALE's, after it: a file from before has the 2X / 4X the option line says, and the full size) */
  int have_g2 = n >= 3 && fscanf(f, " gfx2 %d %d", &g2[0], &g2[1]) == 2;
  if (n >= 3 && fscanf(f, " loader %d", &ld) == 1) G.menu.loader_on = ld != 0;
  int pc[3]; /* (the Windows player's GRAPHICS API, FRAME PACING and FRAME TIMING LOG, after it: a file from before has the defaults) */
  if (n >= 3 && fscanf(f, " pcgfx %d %d %d", &pc[0], &pc[1], &pc[2]) == 3) {
    G.menu.pc_api = pc[0] >= 0 && pc[0] < MENU_PC_APIS ? pc[0] : MENU_PC_API_VULKAN;
    G.menu.pc_pace = pc[1] >= 0 && pc[1] < MENU_PC_PACES ? pc[1] : MENU_PC_PACE_AUTO;
    G.menu.pc_log = pc[2] != 0;
  }
  int tl = 1; /* (TIME LIMIT, after it: on unless the file says off) */
  if (n >= 3 && fscanf(f, " timer %d", &tl) == 1) G.menu.timer_on = tl != 0;
  int an = -1; /* (ANISOTROPIC FILTERING, after it: a file from before keeps save_dir/graphics's aniso, 16 without one) */
  if (n >= 3 && fscanf(f, " aniso %d", &an) == 1 && an >= 0 && an <= 4) G.menu.aniso = an;
  int rt = 1; /* (REV LIMIT BUZZER, after it: on unless the file says off) */
  if (n >= 3 && fscanf(f, " rotary %d", &rt) == 1) G.menu.rev_tone_on = rt != 0;
  int vf = 0; /* (DRAW DISTANCE, after it: the arcade's unless the file says farther) */
  if (n >= 3 && fscanf(f, " farview %d", &vf) == 1 && vf >= 0 && vf < MENU_FAR_STEPS) G.menu.view_far = vf;
  int tr = 1; /* (TAIL LIGHT TRAILS, after it: on unless the file says off) */
  if (n >= 3 && fscanf(f, " trails %d", &tr) == 1) G.menu.trail_on = tr != 0;
  int ct = 0; /* (CENTER TACH, after it: off unless the file says on) */
  if (n >= 3 && fscanf(f, " centertach %d", &ct) == 1) G.menu.center_tach = ct != 0;
  int ar = 0; /* (ASPECT RATIO, after it: FREE unless the file says 4:3 or 16:9) */
  if (n >= 3 && fscanf(f, " aspect %d", &ar) == 1 && ar >= 0 && ar < MENU_ASPECTS) G.menu.aspect = ar;
  int tv = -1; /* (VOLUME > TRAFFIC, after it: 0..10, 5 the arcade's level; a file from before keeps the default) */
  if (n >= 3 && fscanf(f, " traffic_vol %d", &tv) == 1 && tv >= 0 && tv <= 10) G.menu.vol[6] = tv;
  int tyv = -1; /* (VOLUME > TIRES, after it: 0..10, 5 the arcade's level; a file from before keeps the default) */
  if (n >= 3 && fscanf(f, " tires_vol %d", &tyv) == 1 && tyv >= 0 && tyv <= 10) G.menu.vol[7] = tyv;
  int fg = 0, sb = 10, rf = 0; /* (FOG, SPEED BLUR and BUMPER CAMERA FOV, after it: the arcade's unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " fog %d", &fg) == 1 && fg >= 0 && fg < MENU_FOGS) G.menu.fog_lv = fg;
  if (n >= 3 && fscanf(f, " speedblur %d", &sb) == 1 && sb >= 0 && sb <= 10) G.menu.blur_pct = sb;
  if (n >= 3 && fscanf(f, " rooffov %d", &rf) == 1 && rf >= 0 && rf < MENU_ROOF_FOVS) G.menu.roof_fov = rf;
  int gw = 1; /* (NEON GLOW, after it: on unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " glow %d", &gw) == 1) G.menu.glow_on = gw != 0;
  int bf = 0; /* (MIRROR DISTANCE, after it: STANDARD unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " mirrorfar %d", &bf) == 1 && bf >= 0 && bf < MENU_BMS) G.menu.bm_far = bf;
  int of = 1; /* (SPEED CAMERA FLASH, after it: on unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " orvisflash %d", &of) == 1) G.menu.orvis_on = of != 0;
  int dc = 0, cf = 1, cd = 0, lb = 0;
  if (n >= 3 && fscanf(f, " defaultcam %d", &dc) == 1 && dc >= 0 && dc < CAM_CYCLE_COUNT) G.menu.default_cam = dc;
  if (n >= 3 && fscanf(f, " chasefeel %d", &cf) == 1 && cf >= 0 && cf < 3) G.menu.chase_feel = cf;
  if (n >= 3 && fscanf(f, " chasedist %d", &cd) == 1 && cd >= 0 && cd < 4) G.menu.chase_dist = cd;
  if (n >= 3 && fscanf(f, " lastbgm %d", &lb) == 1 && lb >= -1 && lb < 128) G.menu.bgm = lb;
  int cp = 1; /* (CUSTOM MAP PHYSICS, after it: NATIVE unless the file says CLASSIC) */
  if (n >= 3 && fscanf(f, " cmapphys %d", &cp) == 1) G.menu.cmap_phys = cp != 0;
  int rtr = 1; /* (Open Roam's TRAFFIC, after it: on unless the file says off) */
  if (n >= 3 && fscanf(f, " roamtraffic %d", &rtr) == 1) G.menu.roam_traffic = rtr != 0;
  int rr = 1, su = 0, cdc[8]; /* (SPEED UNIT, then each camera's own distance, -1 the default: lines of v1.3.2) */
  if (n >= 3 && fscanf(f, " speedunit %d", &su) == 1) G.menu.speed_mph = su == 1;
  if (n >= 3 && fscanf(f, " replayrec %d", &rr) == 1) G.menu.replay_on = rr != 0;
  if (n >= 3 && fscanf(f, " chasedist2 %d %d %d %d %d %d %d %d", &cdc[0], &cdc[1], &cdc[2], &cdc[3], &cdc[4], &cdc[5], &cdc[6], &cdc[7]) == 8)
    for (int i = 0; i < 8; ++i) G.menu.chase_dist_cam[i] = cdc[i] < -1 || cdc[i] > 3 ? -1 : cdc[i];
  int ga = 0; /* (GO ALL OUT, after it: off unless the file says on) */
  if (n >= 3 && fscanf(f, " allout %d", &ga) == 1) G.menu.all_out = ga != 0;
  int mm = 0; /* (MENU MUSIC, after it: 3DX+'s unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " menumusic %d", &mm) == 1 && mm >= 0 && mm < MENU_MUSICS) G.menu.menu_music = mm;
  G.menu.vs.timer_on = G.menu.timer_on; /* (a file from before the versus had its own: the one that counted for both) */
  int vr[3]; /* (the versus lobby's GAME SETTINGS but GO ALL OUT, after it: TIME LIMIT, TRAFFIC, TRAFFIC DENSITY) */
  if (n >= 3 && fscanf(f, " vsrules %d %d %d", &vr[0], &vr[1], &vr[2]) == 3)
    G.menu.vs.timer_on = vr[0] != 0, G.menu.vs.traffic_on = vr[1] != 0, G.menu.vs.density = vr[2] >= 0 && vr[2] < CAR_DENSITIES ? vr[2] : CAR_DENSITY_ARCADE;
  int dr = 1; /* (DYNAMIC RESOLUTION, after it: on unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " dynres %d", &dr) == 1) G.menu.dyn_res = dr != 0;
  int cv = 0; /* (CHASE CAMERA FOV, after it: the arcade's unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " chasefov %d", &cv) == 1 && cv >= 0 && cv < MENU_ROOF_FOVS) G.menu.chase_fov = cv;
  int ps[3]; /* (VSYNC, FPS LIMIT and AUDIO LATENCY, after it: vsync on, no limit, the normal buffer unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " pcsync %d %d %d", &ps[0], &ps[1], &ps[2]) == 3)
    G.menu.no_vsync = ps[0] != 0, G.menu.fps_cap = ps[1] >= 0 && ps[1] < MENU_FPS_CAPS ? ps[1] : 0, G.menu.audio_lat = ps[2] >= 0 && ps[2] < MENU_AUDIO_LATS ? ps[2] : 0;
  int hp[2]; /* (NETWORK > HOST PORT, after it: random unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " hostport %d %d", &hp[0], &hp[1]) == 2) G.menu.host_fixed = hp[0] != 0, G.menu.host_room = hp[1] >= 0 && hp[1] < 256 ? hp[1] : -1;
  int os = 0; /* (SCREEN RESOLUTION, after it: the panel's own unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " outscale %d", &os) == 1) G.menu.out_scale = os >= 0 && os < MENU_OUT_SCALES ? os : 0;
  int hw = 0; /* (RACE WHEELS, after it: the arcade's unless the file says DETAILED) */
  if (n >= 3 && fscanf(f, " hdwheels %d", &hw) == 1) G.menu.hd_wheels = hw != 0;
  int vw[6]; /* (the car viewer's settings, after it: viewer_open checks each) */
  if (n >= 3 && fscanf(f, " carviewer %d %d %d %d %d %d", &vw[0], &vw[1], &vw[2], &vw[3], &vw[4], &vw[5]) == 6)
    G.menu.vw.set = 1, G.menu.vw.mode = vw[0], G.menu.vw.spin = vw[1], G.menu.vw.bg = vw[2], G.menu.vw.fov = vw[3], G.menu.vw.light = vw[4], G.menu.vw.info = vw[5];
  int sl = 0; /* (STORY DIALOGUE, after it: ON unless the file says otherwise; after the car viewer's line, which a file may not have) */
  if (n >= 3 && fscanf(f, " storylines %d", &sl) == 1) G.menu.story_lines = sl >= 0 && sl < MENU_STORY_LINES ? sl : 0;
  int mv = 10; /* (MENU MUSIC VOLUME, after it: full unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " menuvol %d", &mv) == 1) G.menu.menu_vol = mv >= 0 && mv <= 10 ? mv : 10;
  int rfs = 1; /* (REFUSING CHALLENGERS, after it: shown unless the file says otherwise) */
  if (n >= 3 && fscanf(f, " refusing %d", &rfs) == 1) G.menu.refuse_on = rfs != 0;
  int tsp = G.menu.btn_steer, tcv = 0, ac = 0; /* (the touch keys' SENSITIVITY and CURVE, AUTO-CENTER, after it: a file without them, the touch keys as BUTTON STEERING SPEED had them) */
  if (n >= 3 && fscanf(f, " touchsteer %d %d autocenter %d", &tsp, &tcv, &ac) == 3) {}
  G.menu.touch_speed = tsp < 1 ? 1 : tsp > 10 ? 10 : tsp;
  G.menu.touch_curve = tcv < 0 ? 0 : tcv > 10 ? 10 : tcv;
  G.menu.auto_center = ac < 0 ? 0 : ac > 10 ? 10 : ac;
#ifndef FURA_LITE
  int fcp[7] = { 0, 0, 0, 1, -1, 0, 0 }; /* (the Free Cam's DRONE STICKS, HANDHELD, INVERT STICK, SHOWCASE CAR NAME, COLLISION, AUTO FOCUS and the spectator's race HUD, after it; the last five not in a file from before them) */
  if (n >= 3 && fscanf(f, " freecam %d %d %d %d %d %d %d", &fcp[0], &fcp[1], &fcp[2], &fcp[3], &fcp[4], &fcp[5], &fcp[6]) >= 2) freecam_prefs(fcp, 1);
  int og = 0; /* (GEARS of NPC Versus, Local Multi and free driving, after it: the arcade's unless the file says the car's own) */
  if (n >= 3 && fscanf(f, " owngears %d", &og) == 1) G.menu.own_gears = og != 0;
  int oc = 5; /* (VOLUME > OTHER CARS, after it: 0..10) */
  if (n >= 3 && fscanf(f, " othercars_vol %d", &oc) == 1 && oc >= 0 && oc <= 10) G.menu.vol[8] = oc;
#endif
  hud_set_refusing(G.menu.refuse_on);
#ifdef FURA_LITE
  G.menu.default_cam = 0;
  G.menu.chase_feel = 1;
  G.menu.chase_dist = 0;
  G.camera = 0;
#else
  G.camera = G.menu.default_cam % CAM_CYCLE_COUNT;
#endif
  car_view(CAM_CYCLE_VIEW[G.camera]);
  car_chase_feel(G.menu.chase_feel);
  car_chase_dist(chase_dist_eff());
  fclose(f);
  if (n < 3) return 0;
  G.menu.aa_mode = have_g2 && g2[0] >= 0 && g2[0] <= 2 ? g2[0] : hq[5] ? 2 : 1;
  G.menu.rscale = have_g2 && g2[1] >= 0 && g2[1] <= 6 ? g2[1] : 6;
  G.menu.hires = hires != 0;
  G.menu.hd_tex = hq[0] != 0, G.menu.bloom_on = hq[1] != 0, G.menu.ssao_on = hq[2] != 0;
  G.menu.wet_on = hq[3] != 0, G.menu.paint_on = hq[4] != 0, G.menu.aa4 = hq[5] != 0;
  G.menu.gyro = a >= 0 && a < HUD_STEER_MODES ? a : 0; /* (the steering: hud.h HUD_STEER_*) */
  G.menu.gyro_sens = b >= 1 && b <= 10 ? b : 5;
  G.menu.over_on = c != 0;
  G.menu.sharp_on = d != 0;
  G.menu.pedal_slide = e != 0;
  G.menu.ao_on = ao != 0;
  G.menu.bm_on = bm != 0;
  return 1;
}

static void options_save(void) {
  if (bench_on() || tr_on()) return; /* (its own settings, not the player's) */
  static int last[151] = { -1 };
  int now[151] = { G.menu.gyro, G.menu.gyro_sens, G.menu.over_on, G.menu.sharp_on, G.menu.pedal_slide, G.menu.ao_on,
                  G.menu.bm_on, G.menu.hd_tex, G.menu.bloom_on, G.menu.ssao_on, G.menu.wet_on, G.menu.paint_on,
                  G.menu.aa4, G.menu.hires };
  for (int g = 0; g < 3; ++g)
    now[14 + g * 3] = G.menu.key_k[g], now[15 + g * 3] = G.menu.key_dx[g], now[16 + g * 3] = G.menu.key_dy[g];
  now[27] = G.menu.vol[0], now[28] = G.menu.vol[1], now[29] = G.menu.vol[2], now[30] = G.menu.vol[3];
  now[23] = G.menu.story_test;
  now[24] = G.menu.ta_traffic;
  now[25] = G.menu.readout_on, now[26] = G.menu.fps_on;
  now[31] = G.menu.ten_beep, now[32] = G.menu.mip;
  now[33] = G.menu.phys_on;
  now[34] = G.menu.filter_on, now[35] = G.menu.filter_smooth, now[36] = G.menu.filter_counter, now[37] = G.menu.rum[0], now[38] = G.menu.rum[1], now[39] = G.menu.rum[2], now[40] = G.menu.rum[3], now[41] = G.menu.fullscreen, now[42] = G.menu.btn_steer;
  now[43] = G.menu.vol[4], now[44] = G.menu.vol[5];
  now[45] = G.menu.milage_on;
  now[46] = G.menu.black_lv;
  now[47] = G.menu.vs.auto_ready;
  now[48] = G.menu.net_ping, now[49] = G.menu.net_log;
  now[50] = G.menu.cam_shake;
  for (int e = 0; e < 7; ++e) now[51 + e * 3] = G.menu.el_k[e], now[52 + e * 3] = G.menu.el_dx[e], now[53 + e * 3] = G.menu.el_dy[e];
  for (int g = 3; g < HUD_KEY_GROUPS; ++g) /* (the shift keys' own, after them) */
    now[72 + (g - 3) * 3] = G.menu.key_k[g], now[73 + (g - 3) * 3] = G.menu.key_dx[g], now[74 + (g - 3) * 3] = G.menu.key_dy[g];
  now[78] = G.menu.lock60, now[79] = G.menu.smooth_on, now[80] = G.menu.key_alpha;
  now[81] = G.menu.aa_mode, now[82] = G.menu.rscale, now[83] = G.menu.loader_on;
  now[84] = G.menu.pc_api, now[85] = G.menu.pc_pace, now[86] = G.menu.pc_log;
  now[87] = G.menu.timer_on;
  now[88] = G.menu.aniso;
  now[89] = G.menu.rev_tone_on;
  now[90] = G.menu.view_far;
  now[91] = G.menu.trail_on;
  now[92] = G.menu.center_tach;
  now[93] = G.menu.aspect;
  now[94] = G.menu.vol[6];
  now[95] = G.menu.vol[7];
  now[96] = G.menu.fog_lv, now[97] = G.menu.blur_pct, now[98] = G.menu.roof_fov, now[99] = G.menu.glow_on, now[100] = G.menu.bm_far, now[101] = G.menu.orvis_on;
  now[102] = G.menu.default_cam, now[103] = G.menu.chase_feel, now[104] = G.menu.chase_dist, now[105] = G.menu.bgm;
  now[106] = G.menu.cmap_phys;
  now[107] = G.menu.roam_traffic;
  now[108] = G.menu.speed_mph;
  for (int i = 0; i < 8; ++i) now[109 + i] = G.menu.chase_dist_cam[i];
  now[117] = G.menu.replay_on;
  now[118] = G.menu.all_out;
  now[119] = G.menu.menu_music;
  now[120] = G.menu.vs.timer_on, now[121] = G.menu.vs.traffic_on, now[122] = G.menu.vs.density;
  now[123] = G.menu.dyn_res;
  now[124] = G.menu.chase_fov;
  now[125] = G.menu.no_vsync, now[126] = G.menu.fps_cap, now[127] = G.menu.audio_lat;
  now[128] = G.menu.hd_wheels;
  now[129] = G.menu.vw.set, now[130] = G.menu.vw.mode, now[131] = G.menu.vw.stopped ? G.menu.vw.spin_keep : G.menu.vw.spin, now[132] = G.menu.vw.bg, now[133] = G.menu.vw.fov, now[134] = G.menu.vw.light,
  now[135] = G.menu.vw.info;
  now[136] = G.menu.story_lines;
  now[137] = G.menu.menu_vol;
  now[138] = G.menu.refuse_on;
  now[139] = G.menu.touch_speed, now[140] = G.menu.touch_curve, now[141] = G.menu.auto_center;
  freecam_prefs(&now[142], 0);
  now[149] = G.menu.own_gears;
  now[150] = G.menu.vol[8];
  hud_set_refusing(G.menu.refuse_on); /* (the HUD's copy, as it changes) */
  static int host_was[3] = { -1, -1, -1 }; /* (HOST PORT and SCREEN RESOLUTION: not in now[], full) */
  const int host_now = host_was[0] != G.menu.host_fixed || host_was[1] != G.menu.host_room || host_was[2] != G.menu.out_scale;
  host_was[0] = G.menu.host_fixed, host_was[1] = G.menu.host_room, host_was[2] = G.menu.out_scale;
  now[12] = G.menu.aa_mode == 2; /* (the option line's 4X, as it was) */
  if (G.options_global && !host_now && !memcmp(now, last, sizeof now)) return;
  char path[1100];
  snprintf(path, sizeof path, "%s/option", G.save_dir);
  FILE *f = fopen(path, "w");
  if (!f) return;
  fprintf(f, "option %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", now[0], now[1], now[2], now[3], now[4], now[5], now[6],
          now[7], now[8], now[9], now[10], now[11], now[12], now[13]);
  fprintf(f, "keys %d %d %d %d %d %d %d %d %d\n", now[14], now[15], now[16], now[17], now[18], now[19], now[20], now[21],
          now[22]);
  fprintf(f, "test %d\n", now[23]);
  fprintf(f, "traffic %d\n", now[24]);
  fprintf(f, "hud %d %d\n", now[25], now[26]);
  fprintf(f, "beep %d\n", now[31]);
  fprintf(f, "mip %d\n", now[32]);
  fprintf(f, "volume %d %d %d %d\n", now[27], now[28], now[29], now[30]);
  fprintf(f, "phys %d\n", now[33]);
  fprintf(f, "filter3 %d %d %d\n", now[34], now[35], now[36]);
  fprintf(f, "rumble4 %d %d %d %d\n", now[37], now[38], now[39], now[40]);
  fprintf(f, "window %d\n", now[41]);
  fprintf(f, "btnsteer %d\n", now[42]);
  fprintf(f, "balance %d %d\n", now[43], now[44]);
  fprintf(f, "milage %d\n", now[45]);
  fprintf(f, "black %d\n", now[46]);
  fprintf(f, "vsauto %d\n", now[47]);
  fprintf(f, "netopt %d %d\n", now[48], now[49]);
  fprintf(f, "camshake %d\n", now[50]);
  fprintf(f, "hudel");
  for (int i = 51; i < 72; ++i) fprintf(f, " %d", now[i]);
  fprintf(f, "\n");
  fprintf(f, "keys2");
  for (int i = 72; i < 78; ++i) fprintf(f, " %d", now[i]);
  fprintf(f, "\n");
  fprintf(f, "lock60 %d\n", now[78]);
  fprintf(f, "smooth %d\n", now[79]);
  fprintf(f, "touchalpha %d\n", now[80]);
  fprintf(f, "gfx2 %d %d\n", now[81], now[82]);
  fprintf(f, "loader %d\n", now[83]);
  fprintf(f, "pcgfx %d %d %d\n", now[84], now[85], now[86]);
  fprintf(f, "timer %d\n", now[87]);
  fprintf(f, "aniso %d\n", now[88]);
  fprintf(f, "rotary %d\n", now[89]);
  fprintf(f, "farview %d\n", now[90]);
  fprintf(f, "trails %d\n", now[91]);
  fprintf(f, "centertach %d\n", now[92]);
  fprintf(f, "aspect %d\n", now[93]);
  fprintf(f, "traffic_vol %d\n", now[94]);
  fprintf(f, "tires_vol %d\n", now[95]);
  fprintf(f, "fog %d\n", now[96]);
  fprintf(f, "speedblur %d\n", now[97]);
  fprintf(f, "rooffov %d\n", now[98]);
  fprintf(f, "glow %d\n", now[99]);
  fprintf(f, "mirrorfar %d\n", now[100]);
  fprintf(f, "orvisflash %d\n", now[101]);
  fprintf(f, "defaultcam %d\n", now[102]);
  fprintf(f, "chasefeel %d\n", now[103]);
  fprintf(f, "chasedist %d\n", now[104]);
  fprintf(f, "lastbgm %d\n", now[105]);
  fprintf(f, "cmapphys %d\n", now[106]);
  fprintf(f, "roamtraffic %d\n", now[107]);
#ifndef FURA_LITE
  fprintf(f, "speedunit %d\n", now[108]);
  fprintf(f, "replayrec %d\n", now[117]);
  fprintf(f, "chasedist2");
  for (int i = 109; i < 117; ++i) fprintf(f, " %d", now[i]);
  fprintf(f, "\n");
#endif
  fprintf(f, "allout %d\n", now[118]);
  fprintf(f, "menumusic %d\n", now[119]);
  fprintf(f, "vsrules %d %d %d\n", now[120], now[121], now[122]);
  fprintf(f, "dynres %d\n", now[123]);
  fprintf(f, "chasefov %d\n", now[124]);
  fprintf(f, "pcsync %d %d %d\n", now[125], now[126], now[127]);
  fprintf(f, "hostport %d %d\n", G.menu.host_fixed, G.menu.host_room);
  fprintf(f, "outscale %d\n", G.menu.out_scale);
  fprintf(f, "hdwheels %d\n", now[128]);
  if (now[129]) fprintf(f, "carviewer %d %d %d %d %d %d\n", now[130], now[131], now[132], now[133], now[134], now[135]); /* (EXTRAS' CAR VIEWER, once it has been opened) */
  fprintf(f, "storylines %d\n", now[136]);
  fprintf(f, "menuvol %d\n", now[137]);
  fprintf(f, "refusing %d\n", now[138]);
  fprintf(f, "touchsteer %d %d autocenter %d\n", now[139], now[140], now[141]);
#ifndef FURA_LITE
  fprintf(f, "freecam %d %d %d %d %d %d %d\n", now[142], now[143], now[144], now[145], now[146], now[147], now[148]);
  fprintf(f, "owngears %d\n", now[149]);
  fprintf(f, "othercars_vol %d\n", now[150]);
#endif
  fclose(f);
  memcpy(last, now, sizeof last);
  G.options_global = 1;
}

/* a garage's "name" line into name (left as it is for another line) */
static void name_read(const char *line, short name[5]) {
  int c[5];
  if (sscanf(line, "name %d %d %d %d %d", &c[0], &c[1], &c[2], &c[3], &c[4]) != 5) return;
  for (int i = 0, end = 0; i < 5; ++i) {
    end |= c[i] < 0 || c[i] >= 256;
    name[i] = (short)(end ? -1 : c[i]);
  }
}

/* A garage's lines about a car this build has not (a Gemballa card made on a Japan build or on the export build with them, issue 79; a car of a
 * build to come): none of it is shown, and it is all written back as it was after the cars that are, so that the garage loses nothing when it
 * goes back to the build that has them. Any line whose last field is a car's label is one; the others are the garage's own (gearbox, name...). */
static char *GARAGE_KEPT;
static size_t GARAGE_KEPT_LEN;
static int GARAGE_KEPT_OWN; /* (its cards: the "own" lines) */

static void garage_keep(const char *line) {
  size_t l = strlen(line);
  if (GARAGE_KEPT_LEN + l > (1u << 20)) return;
  char *k = realloc(GARAGE_KEPT, GARAGE_KEPT_LEN + l + 2);
  if (!k) return;
  GARAGE_KEPT = k;
  memcpy(GARAGE_KEPT + GARAGE_KEPT_LEN, line, l);
  GARAGE_KEPT_LEN += l;
  if (!l || GARAGE_KEPT[GARAGE_KEPT_LEN - 1] != '\n') GARAGE_KEPT[GARAGE_KEPT_LEN++] = '\n';
  GARAGE_KEPT[GARAGE_KEPT_LEN] = 0;
  GARAGE_KEPT_OWN += !strncmp(line, "own ", 4);
}

/* a car line's label not this build's: the line is kept (garage_keep) and 1, else 0 */
static int garage_unknown(const char *line, const char *label) {
  int mk, c, sl;
  if (car_by_label(label, &mk, &c, &sl)) return 0;
  garage_keep(line);
  return 1;
}

#ifndef FURA_LITE
static int car_packs_on(void) {
  int cars = 0;
  for (int i = 0; i < dlc_count(); ++i) cars += dlc_get(i)->type == DLC_TYPE_CARS && dlc_get(i)->enabled;
  return cars;
}
/* the car packs' page; with more of them than fit, those with a card in a save come before the others */
static void car_packs_load(void) {
  char path[1100], line[256], *ids = NULL;
  size_t len = 0;
  for (int n = 1; n <= MENU_SAVES && car_packs_on() > CARDLC_MAX; ++n) {
    snprintf(path, sizeof path, "%s/garage%d", G.save_dir, n);
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f)) {
      char id[200];
      if (sscanf(line, "own %*d %*d %*f CUSTOM %199[^\n]", id) != 1) continue;
      char *dup = strstr(id, " #");
      if (dup) *dup = 0;
      const size_t l = strlen(id);
      char *more = realloc(ids, len + l + 3);
      if (!more) break;
      ids = more;
      len += (size_t)sprintf(ids + len, "\n%s\n", id);
    }
    if (f) fclose(f);
  }
  cardlc_load(CARDLC_PACK0, ids);
  free(ids);
}
#endif

static void garage_keys_load(void);
static void garage_load(void) {
  char path[1100], line[256], label[200];
  free(GARAGE_KEPT), GARAGE_KEPT = NULL, GARAGE_KEPT_LEN = 0, GARAGE_KEPT_OWN = 0;
  snprintf(path, sizeof path, "%s/garage%d", G.save_dir, G.menu.save_slot);
  FILE *f = G.menu.save_slot ? fopen(path, "r") : NULL;
  if (!f && G.menu.save_slot) {
    /* (a write that was cut between removing the old file and moving the new one in: the new one is complete, it was checked first) */
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s/garage%d.tmp", G.save_dir, G.menu.save_slot);
    if (access(tmp, R_OK) == 0 && rename(tmp, path) == 0) f = fopen(path, "r");
  }
  if (!f) return;
  static unsigned char marked[MENU_GARAGE_MAKERS][MENU_GARAGE_SLOTS];
  memset(marked, 0, sizeof marked);
  int a, b, legacy = 0, t5[5];
  while (fgets(line, sizeof line, f)) {
    if (sscanf(line, "gearbox %d", &a) == 1) G.menu.manual = a != 0;
    name_read(line, G.menu.name);
    int c2, d2 = 1;
    if (!G.options_global && sscanf(line, "option %d %d %d %d", &a, &b, &c2, &d2) >= 3) {
      G.menu.gyro = a >= 0 && a < HUD_STEER_MODES ? a : 0;
      G.menu.gyro_sens = b >= 1 && b <= 10 ? b : 5;
      G.menu.over_on = c2 != 0;
      G.menu.sharp_on = d2 != 0;
    }
    /* a garage from before the cars: the story's progress (st_div, st_bits; an older one's
     * "story <next select>" counted the selects one after the other) */
    if (sscanf(line, "story_div %d", &a) == 1 && a >= 0) G.menu.st_div = a, legacy = 1;
    if (sscanf(line, "story_bits %d", &a) == 1) G.menu.st_bits = a & 0xfffff, legacy = 1;
    if (sscanf(line, "story %d", &a) == 1 && a > 0 && a < 100)
      G.menu.st_div = a / 20, G.menu.st_bits = (1 << (a % 20)) - 1, legacy = 1;
    int c3;
    long long born;
    double odo;
    if (sscanf(line, "own %d %lld %lf %199[^\n]", &a, &born, &odo, label) == 4) {
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      const int known = car_by_label(label, &mk, &c, &sl);
      if (known && cardb_is_custom(mk) && a >= CARDB_CARS[mk][c].ncolors) a = 0; /* (its pack made again with fewer colours: the card stays) */
      if (known && menu_own_find(&G.menu, mk, c, menu_slot_dup(&G.menu, mk, sl)) < 0 && G.menu.n_own < MENU_OWN_MAX &&
          a >= 0 && a < CARDB_CARS[mk][c].ncolors) {
        G.menu.own[G.menu.n_own++] = (menu_own){ (signed char)mk, (short)c, (signed char)a, born, odo, (signed char)(menu_slot_dup(&G.menu, mk, sl)), { -2, -1, -1, -1, -1 } };
        G.menu.own[G.menu.n_own - 1].odo0 = odo; /* (this time's distance counts from here) */
      }
      continue;
    }
    char hx[72];
    if (sscanf(line, "ckey %64s %199[^\n]", hx, label) == 2 && strlen(hx) == 64) { /* the card's online key */
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl)) {
        int k = menu_own_find(&G.menu, mk, c, menu_slot_dup(&G.menu, mk, sl));
        if (k >= 0 && cardkey_unhex(hx, G.menu.own[k].key)) G.menu.own[k].has_key = 1;
      }
      continue;
    }
    long long used;
    if (sscanf(line, "cused %lld %199[^\n]", &used, label) == 2) { /* when a car was last driven */
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl)) {
        int k = menu_own_find(&G.menu, mk, c, menu_slot_dup(&G.menu, mk, sl));
        if (k >= 0) G.menu.own[k].used = used;
      }
      continue;
    }
    if (sscanf(line, "cname %d %d %d %d %d %199[^\n]", &t5[0], &t5[1], &t5[2], &t5[3], &t5[4], label) == 6) { /* a car's own name */
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl)) {
        int k = menu_own_find(&G.menu, mk, c, menu_slot_dup(&G.menu, mk, sl));
        for (int i = 0, end = 0; k >= 0 && i < 5; ++i) {
          end |= t5[i] < 0 || t5[i] >= 256;
          G.menu.own[k].name[i] = (short)(end ? -1 : t5[i]);
        }
      }
      continue;
    }
    if (sscanf(line, "cstory %d %d %199[^\n]", &a, &b, label) == 3) {
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl) && a >= 0) G.menu.st_div_car[mk][sl] = a, G.menu.st_bits_car[mk][sl] = b & 0xfffff;
      continue;
    }
    if (sscanf(line, "cstorymax %d %d %199[^\n]", &a, &b, label) == 3) { /* (the furthest the story got: CHAPTER SET's; a build before it skips the line) */
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl) && a >= 0) G.menu.st_max_div_car[mk][sl] = a, G.menu.st_max_bits_car[mk][sl] = b & 0xfffff;
      continue;
    }
    if (sscanf(line, "ccheck %d %d %199[^\n]", &a, &b, label) == 3) {
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a < 3 && b >= 0)
        G.menu.meter_car[mk][sl] = (signed char)a, G.menu.sound_car[mk][sl] = (signed char)(b < 3 ? b : 0); /* (3 and up: the music of DLC packs before v1.6.0) */
      continue;
    }
    char pack[56];
    if (sscanf(line, "cmusic %55[^\t]\t%199[^\n]", pack, label) == 2) { /* (the car's music pack, by its folder's name: kept when the pack is away) */
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl)) G.menu.music_car[mk][sl] = (short)music_key(pack);
      continue;
    }
    if (sscanf(line, "cbonus %d %199[^\n]", &a, label) == 2) {
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a < 16) G.menu.st_bonus_car[mk][sl] = (unsigned char)a;
      continue;
    }
    if (sscanf(line, "caura %d %d %199[^\n]", &a, &b, label) == 3) { /* (the aura's bytes, issue 180: a car without the line keeps a new card's 3, 3) */
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a <= 6 && b >= 0 && b <= 6) G.menu.cool_wild_car[mk][sl] = (signed char)a, G.menu.smooth_rough_car[mk][sl] = (signed char)b;
      continue;
    }
    if (sscanf(line, "cstar %d %d %199[^\n]", &a, &b, label) == 3) {
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a <= 999999 && b >= 0 && b <= 999999)
        G.menu.vs_stars_car[mk][sl] = a, G.menu.vs_count_car[mk][sl] = b;
      continue;
    }
    if (sscanf(line, "cclass %d %199[^\n]", &a, label) == 2) {
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a < HUD_CLASSES) G.menu.class_car[mk][sl] = (signed char)a;
      continue;
    }
    if (sscanf(line, "ctitle %d %d %d %199[^\n]", &a, &b, &c3, label) == 4) {
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl)) {
        G.menu.title_car[mk][sl] = (short)(a > 0 && a < 0x7fff ? a : 0);
        G.menu.st_streak_car[mk][sl] = (short)(b >= 0 && b < 0x7fff ? b : 0);
        G.menu.vs_wins_car[mk][sl] = c3 >= 0 ? c3 : 0;
      }
      continue;
    }
    if (sscanf(line, "sttune %d %d %d %199[^\n]", &a, &b, &c3, label) == 4) {
      if (garage_unknown(line, label)) continue;
      for (int once = 1, mk, c, sl; once; once = 0)
          if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a <= CAR_TUNE_MAX && b >= 0 && b <= CAR_TUNE_MAX && c3 >= 0 && c3 < 20) {
            G.menu.st_power[mk][sl] = (signed char)a;
            G.menu.st_handling[mk][sl] = (signed char)b;
            G.menu.st_gauge[mk][sl] = (signed char)c3;
          }
      continue;
    }
    if (sscanf(line, "cplays %d %d %199[^\n]", &a, &b, label) == 3) { /* the card's plays and the special colour it wears */
      if (garage_unknown(line, label)) continue;
      for (int once = 1, mk, c, sl; once; once = 0)
          if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a <= 30000 && b >= 0 && b <= 10) {
            G.menu.card_plays[mk][sl] = (short)a;
            G.menu.ccolor[mk][sl] = (signed char)b;
          }
      continue;
    }
    if (sscanf(line, "cdress %d %199[^\n]", &a, label) == 2) {
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl)) marked[mk][sl] = 1;
      continue;
    }
    if (sscanf(line, "dress %d %d %199[^\n]", &a, &b, label) == 3) {
      if (garage_unknown(line, label)) continue;
      for (int once = 1, mk, c, sl; once; once = 0)
          if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a <= 63 && b >= 0 && b <= 3) {
            G.menu.dress_lv[mk][sl] = (signed char)a;
            G.menu.aero[mk][sl] = (signed char)b;
          }
      continue;
    }
    if (sscanf(line, "wear %d %d %d %199[^\n]", &a, &b, &c3, label) == 4) {
      if (garage_unknown(line, label)) continue;
      for (int once = 1, mk, c, sl; once; once = 0)
          if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a <= 1 && b >= 0 && b <= 4 && c3 >= 0 && c3 <= 3) {
            G.menu.mirror[mk][sl] = (signed char)a;
            G.menu.wing[mk][sl] = (signed char)b;
            G.menu.bonnet[mk][sl] = (signed char)c3;
          }
      continue;
    }
    if (sscanf(line, "clivery %d %199[^\n]", &a, label) == 2) { /* (its slot is kept though it may be empty now) */
      if (garage_unknown(line, label)) continue;
      for (int once = 1, mk, c, sl; once; once = 0)
          if (car_by_label(label, &mk, &c, &sl) && a > 0 && a <= LIV_SLOTS) G.menu.livery[mk][sl] = (unsigned char)a;
      continue;
    }
    if (sscanf(line, "vinyl %d %199[^\n]", &a, label) == 2) {
      if (garage_unknown(line, label)) continue;
      for (int once = 1, mk, c, sl; once; once = 0)
          if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a < 100) G.menu.vinyl[mk][sl] = (unsigned char)a;
      continue;
    }
    if (sscanf(line, "ccage %d %199[^\n]", &a, label) == 2) { /* the roll cage's colour (issue 120; a build before it drops the line) */
      if (garage_unknown(line, label)) continue;
      for (int once = 1, mk, c, sl; once; once = 0)
          if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a < MENU_CAGE_COLORS) G.menu.cage[mk][sl] = (signed char)a;
      continue;
    }
    if (sscanf(line, "neon %d %199[^\n]", &a, label) == 2) {
      if (garage_unknown(line, label)) continue;
      for (int once = 1, mk, c, sl; once; once = 0)
          if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a <= 12) G.menu.neon[mk][sl] = (signed char)a;
      continue;
    }
    if (sscanf(line, "wheel %d %199[^\n]", &a, label) == 2) {
      if (garage_unknown(line, label)) continue;
      for (int once = 1, mk, c, sl; once; once = 0)
          if (car_by_label(label, &mk, &c, &sl) && a >= 0 && a <= 255) G.menu.wheel[mk][sl] = (unsigned char)a;
      continue;
    }
    int t[11];
    if (sscanf(line, "ten %d %d %d %d %d %d %d %d %d %d %d %d", &a, &t[0], &t[1], &t[2], &t[3], &t[4], &t[5], &t[6], &t[7],
               &t[8], &t[9], &t[10]) == 12 && a >= 0 && a < 10) {
      for (int i = 0; i < 11; ++i) G.menu.ten_result[a][i] = (signed char)(t[i] >= 0 && t[i] <= 3 ? t[i] : 0);
      legacy |= 2;
      continue;
    }
    if (sscanf(line, "cten %d %d %d %d %d %d %d %d %d %d %d %d %199[^\n]", &a, &t[0], &t[1], &t[2], &t[3], &t[4], &t[5],
               &t[6], &t[7], &t[8], &t[9], &t[10], label) == 13 && a >= 0 && a < 10) {
      if (garage_unknown(line, label)) continue;
      int mk, c, sl;
      if (car_by_label(label, &mk, &c, &sl))
        for (int i = 0; i < 11; ++i) G.menu.ten_car[mk][sl][a][i] = (signed char)(t[i] >= 0 && t[i] <= 3 ? t[i] : 0);
      continue;
    }
    if (sscanf(line, "tune %d %d %199[^\n]", &a, &b, label) != 3) continue;
    if (garage_unknown(line, label)) continue;
    for (int once = 1, mk, c, sl; once; once = 0)
          if (car_by_label(label, &mk, &c, &sl) && b >= CAR_TUNE_TOTAL - CAR_TUNE_MAX && b <= CAR_TUNE_MAX) {
          G.menu.tune_full[mk][sl] = (signed char)(a != 0);
          G.menu.tune_power[mk][sl] = (signed char)b;
        }
  }
  fclose(f);
  for (int k = 0; k < G.menu.n_own; ++k) menu_story_max(&G.menu, G.menu.own[k].maker, menu_own_slot(&G.menu, &G.menu.own[k])); /* (a save from before cstorymax: the set it is at) */
  if (!G.menu.n_own && !GARAGE_KEPT_OWN) garage_adopt_cars(legacy); /* (a garage with cards, all of a car this build has not, is not one from before the cars) */
  if (GARAGE_KEPT_OWN) fprintf(stderr, "garage%d: %d card(s) of cars this build has not, kept as they are (not shown)\n", G.menu.save_slot, GARAGE_KEPT_OWN);
  /* a card with no "cdress" line is from before the dress-up parts were won in Ghost Versus Battle: it had every part open, and keeps them */
  for (int k = 0; k < G.menu.n_own; ++k) {
    int mk = G.menu.own[k].maker, sl = menu_own_slot(&G.menu, &G.menu.own[k]);
    if (cardb_is_rival(mk, G.menu.own[k].car)) { /* (a story rival's car wears nothing, whatever the file says) */
      G.menu.dress_lv[mk][sl] = G.menu.aero[mk][sl] = G.menu.mirror[mk][sl] = G.menu.wing[mk][sl] = G.menu.bonnet[mk][sl] = G.menu.neon[mk][sl] = G.menu.ccolor[mk][sl] = 0;
      G.menu.wheel[mk][sl] = G.menu.vinyl[mk][sl] = 0;
      if (!cardb_is_custom(mk) || !cardlc_livery(G.menu.own[k].car)) G.menu.livery[mk][sl] = 0;
      G.menu.cage[mk][sl] = 0;
      continue;
    }
    if (!marked[mk][sl] && G.menu.dress_lv[mk][sl] < 63) G.menu.dress_lv[mk][sl] = 63, G.menu.garage_changed = 1;
  }
  garage_keys_load();
  /* the cars' own names: a car from before them is called by the player's name, and */
  for (int k = 0; k < G.menu.n_own; ++k)
    if (G.menu.own[k].name[0] < 0) memcpy(G.menu.own[k].name, G.menu.name, sizeof G.menu.own[k].name);
  menu_own_sort(&G.menu);
  /* (a garage from before the classes: each car's from its results) */
  menu_class_update(&G.menu);
}

/* The cards' online keys are in the garage (ckey lines) and also in garage<n>.keys, with each card's birth time: a build from before the online
 * services (1.2.4 and older) writes the garage without the lines it does not know, so going back to one and racing would drop every key, and the
 * cards would come back to the servers as new players (their crowns, ghosts and name gone). That file it never touches; a card without a key in
 * the garage takes its own back from there (the same car AND the same birth: a card deleted and bought again is a new card). */
static void garage_keys_path(char *path, size_t n) { snprintf(path, n, "%s/garage%d.keys", G.save_dir, G.menu.save_slot); }
static void garage_keys_load(void) {
  char path[1100], line[400], hx[72], label[200];
  long long born;
  if (!G.menu.save_slot) return;
  garage_keys_path(path, sizeof path);
  FILE *f = fopen(path, "r");
  if (!f) return;
  int back = 0;
  while (fgets(line, sizeof line, f)) {
    if (sscanf(line, "key %64s %lld %199[^\n]", hx, &born, label) != 3 || strlen(hx) != 64) continue;
    int mk, c, sl;
    if (!car_by_label(label, &mk, &c, &sl)) continue;
    const int k = menu_own_find(&G.menu, mk, c, menu_slot_dup(&G.menu, mk, sl));
    if (k < 0 || G.menu.own[k].has_key || G.menu.own[k].born != born) continue;
    if (cardkey_unhex(hx, G.menu.own[k].key)) G.menu.own[k].has_key = 1, ++back, G.menu.garage_changed = 1;
  }
  fclose(f);
  if (back) fprintf(stderr, "garage%d: %d card key(s) taken back from garage%d.keys (the garage was written by an older build)\n", G.menu.save_slot, back, G.menu.save_slot);
}
static void garage_keys_save(void) {
  char path[1100], tmp[1110];
  int any = 0;
  for (int k = 0; k < G.menu.n_own; ++k) any |= G.menu.own[k].has_key;
  if (!any || !G.menu.save_slot) return; /* (no key yet: nothing to keep; an old file stays, matched by birth) */
  garage_keys_path(path, sizeof path);
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *f = fopen(tmp, "w");
  if (!f) return;
  for (int k = 0; k < G.menu.n_own; ++k) {
    const menu_own *o = &G.menu.own[k];
    if (!o->has_key) continue;
    char lb[220], hx[65];
    const char *label = card_label(o, lb, sizeof lb);
    cardkey_hex(o->key, 32, hx);
    fprintf(f, "key %s %lld %s\n", hx, o->born, label);
  }
  int bad = fflush(f) != 0 || ferror(f);
  bad |= fclose(f) != 0;
  if (bad) {
    remove(tmp);
    return;
  }
#ifdef _WIN32
  remove(path);
#endif
  rename(tmp, path);
}

/* The garage file is written whole to garage<n>.tmp, checked, and moved over the old one; the file it replaces is kept as
 * garage<n>.bak (the first write of each run, i.e. what was loaded), so a crash or a full disk never costs a car. */
static int count_own(const char *path) {
  FILE *f = fopen(path, "r");
  char line[256];
  int n = 0;
  while (f && fgets(line, sizeof line, f)) n += strncmp(line, "own ", 4) == 0;
  if (f) fclose(f);
  return n;
}

static void garage_save(void) {
  if (bench_on() || tr_on()) return;
  if (G.menu.lab_active) return; /* Experimental Lab is sandboxed: never pollute garage odo/stars/wins */
  char path[1100], tmp[1100], bak[1100];
  if (!G.menu.save_slot) return;
  snprintf(path, sizeof path, "%s/garage%d", G.save_dir, G.menu.save_slot);
  snprintf(tmp, sizeof tmp, "%s/garage%d.tmp", G.save_dir, G.menu.save_slot);
  snprintf(bak, sizeof bak, "%s/garage%d.bak", G.save_dir, G.menu.save_slot);
  FILE *f = fopen(tmp, "w");
  if (!f) return;
  fprintf(f, "gearbox %d\n", G.menu.manual);
  fprintf(f, "option %d %d %d %d\n", G.menu.gyro, G.menu.gyro_sens, G.menu.over_on, G.menu.sharp_on);
  /* the player's name (namedb.h's characters, -1 past its end) */
  fprintf(f, "name %d %d %d %d %d\n", G.menu.name[0], G.menu.name[1], G.menu.name[2], G.menu.name[3], G.menu.name[4]);
  /* the cars, in the order they came; each one's story and 10-in-a-row results and class
   * (raised to its results' here, as clRaceThread::fini does after each race: never lowered) */
  menu_class_update(&G.menu);
  for (int k = 0; k < G.menu.n_own; ++k) {
    const menu_own *o = &G.menu.own[k];
    char lb[220];
    const char *label = card_label(o, lb, sizeof lb);
    int mk = o->maker, sl = menu_own_slot(&G.menu, o);
    fprintf(f, "own %d %lld %.0f %s\n", o->color, o->born, o->odo, label);
    fprintf(f, "cname %d %d %d %d %d %s\n", o->name[0], o->name[1], o->name[2], o->name[3], o->name[4], label);
    if (o->used) fprintf(f, "cused %lld %s\n", o->used, label);
    if (o->has_key) { /* the online services' key (cardkey.h) */
      char hx[65];
      cardkey_hex(o->key, 32, hx);
      fprintf(f, "ckey %s %s\n", hx, label);
    }
    fprintf(f, "cstory %d %d %s\n", G.menu.st_div_car[mk][sl], G.menu.st_bits_car[mk][sl], label);
    if (G.menu.st_max_div_car[mk][sl] > G.menu.st_div_car[mk][sl] || G.menu.st_max_bits_car[mk][sl] != G.menu.st_bits_car[mk][sl]) fprintf(f, "cstorymax %d %d %s\n", G.menu.st_max_div_car[mk][sl], G.menu.st_max_bits_car[mk][sl], label);
    fprintf(f, "cclass %d %s\n", G.menu.class_car[mk][sl], label);
    /* the versus stars and count (the card's +0x180, +0x17c) */
    fprintf(f, "cstar %d %d %s\n", G.menu.vs_stars_car[mk][sl], G.menu.vs_count_car[mk][sl], label);
    /* the aura's bytes (the card's +0x184 cool_wild, +0x185 smooth_rough), only once a versus moved them */
    if (G.menu.cool_wild_car[mk][sl] != 3 || G.menu.smooth_rough_car[mk][sl] != 3) fprintf(f, "caura %d %d %s\n", G.menu.cool_wild_car[mk][sl], G.menu.smooth_rough_car[mk][sl], label);
    /* the story bonuses' flags (the card's +0x279, +0x186, +0x278, +0x187) */
    fprintf(f, "cbonus %d %s\n", G.menu.st_bonus_car[mk][sl], label);
    /* the card check's meter (+0x26c) and BGM sound source (plus stable pack ID for custom/DLC BGM) */
    fprintf(f, "ccheck %d %d %s\n", G.menu.meter_car[mk][sl], G.menu.sound_car[mk][sl], label);
    if (G.menu.music_car[mk][sl]) fprintf(f, "cmusic %s\t%s\n", music_key_id(G.menu.music_car[mk][sl]), label);
    /* (the dress-up level below is what the card has won: garage_load) */
    fprintf(f, "cdress 1 %s\n", label);
    fprintf(f, "ctitle %d %d %d %s\n", G.menu.title_car[mk][sl], G.menu.st_streak_car[mk][sl], G.menu.vs_wins_car[mk][sl], label);
    for (int c = 0; c < 10; ++c) {
      const signed char *t = G.menu.ten_car[mk][sl][c];
      int any = 0;
      for (int i = 0; i < 11; ++i) any |= t[i];
      if (!any) continue;
      fprintf(f, "cten %d", c);
      for (int i = 0; i < 11; ++i) fprintf(f, " %d", t[i]);
      fprintf(f, " %s\n", label);
    }
  }
  /* the tune and parts: a line for each model (its first card, as the garage has always had them), and for each card past the
   * first of a model, its label with its dup */
  for (int pass = 0; pass < 2; ++pass)
    for (int mk = 0; mk < CARDB_ALL; ++mk)
      for (int c = 0; c < CARDB_NCARS[mk]; ++c) {
        int dups = pass ? MENU_DUPS : 1;
        for (int d = pass; d < dups; ++d) {
          if ((d || cardb_is_custom(mk)) && menu_own_find(&G.menu, mk, c, d) < 0) continue; /* (no card: nothing to keep) */
          int sl = menu_car_slot(&G.menu, mk, c, d);
          menu_own tmpo = { (signed char)mk, (short)c, 0, 0, 0, (signed char)d };
          char lb[220];
          const char *label = card_label(&tmpo, lb, sizeof lb);
          fprintf(f, "tune %d %d %s\n", G.menu.tune_full[mk][sl], G.menu.tune_power[mk][sl], label);
          fprintf(f, "sttune %d %d %d %s\n", G.menu.st_power[mk][sl], G.menu.st_handling[mk][sl], G.menu.st_gauge[mk][sl], label);
          if (G.menu.dress_lv[mk][sl] || G.menu.aero[mk][sl])
            fprintf(f, "dress %d %d %s\n", G.menu.dress_lv[mk][sl], G.menu.aero[mk][sl], label);
          if (G.menu.card_plays[mk][sl] || G.menu.ccolor[mk][sl])
            fprintf(f, "cplays %d %d %s\n", G.menu.card_plays[mk][sl], G.menu.ccolor[mk][sl], label);
          if (G.menu.mirror[mk][sl] || G.menu.wing[mk][sl] || G.menu.bonnet[mk][sl])
            fprintf(f, "wear %d %d %d %s\n", G.menu.mirror[mk][sl], G.menu.wing[mk][sl], G.menu.bonnet[mk][sl], label);
          if (G.menu.wheel[mk][sl]) fprintf(f, "wheel %d %s\n", G.menu.wheel[mk][sl], label);
          if (G.menu.neon[mk][sl]) fprintf(f, "neon %d %s\n", G.menu.neon[mk][sl], label);
          if (G.menu.vinyl[mk][sl]) fprintf(f, "vinyl %d %s\n", G.menu.vinyl[mk][sl], label);
          if (G.menu.livery[mk][sl]) fprintf(f, "clivery %d %s\n", G.menu.livery[mk][sl], label);
          if (G.menu.cage[mk][sl]) fprintf(f, "ccage %d %s\n", G.menu.cage[mk][sl], label);
        }
      }
  if (GARAGE_KEPT_LEN) fwrite(GARAGE_KEPT, 1, GARAGE_KEPT_LEN, f); /* (the cars this build has not, as they were) */
  int bad = fflush(f) != 0 || ferror(f);
  bad |= fclose(f) != 0;
  if (bad) {
    fprintf(stderr, "garage%d: write failed, the old file kept\n", G.menu.save_slot);
    remove(tmp);
    return;
  }
  /* (a file that would hold fewer cars than the one it replaces: that one is kept apart, whatever happens to the .bak) */
  if (access(path, F_OK) == 0 && count_own(path) > count_own(tmp)) {
    char keep[1200];
    snprintf(keep, sizeof keep, "%s/garage%d.%lld.fewer", G.save_dir, G.menu.save_slot, (long long)time(NULL));
    FILE *s = fopen(path, "rb"), *d = fopen(keep, "wb");
    char buf[4096];
    size_t r;
    while (s && d && (r = fread(buf, 1, sizeof buf, s)) > 0) fwrite(buf, 1, r, d);
    if (s) fclose(s);
    if (d) fclose(d);
    fprintf(stderr, "garage%d: fewer cars than before, the old file kept as %s\n", G.menu.save_slot, keep);
  }
  static int backed_up[MENU_SAVES + 1];
  if (G.menu.save_slot >= 0 && G.menu.save_slot <= MENU_SAVES && !backed_up[G.menu.save_slot] && access(path, F_OK) == 0) {
    backed_up[G.menu.save_slot] = 1;
    remove(bak);
    rename(path, bak);
  }
#ifdef _WIN32
  remove(path); /* (Windows' rename does not replace) */
#endif
  if (rename(tmp, path) != 0) fprintf(stderr, "garage%d: could not move the new file in\n", G.menu.save_slot);
  garage_keys_save();
}

/* ---- the port's saves (menu.c's SAVE DATA screen): save n (1..MENU_SAVES) is
 * save_dir/garage<n> and records<n>, save_dir/slot names the one in use. A garage and
 * records from before the saves become save 1. ---- */
static void save_slot_write(void) {
  char path[1100];
  snprintf(path, sizeof path, "%s/slot", G.save_dir);
  FILE *f = fopen(path, "w");
  if (!f) return;
  fprintf(f, "%d\n", G.menu.save_slot);
  fclose(f);
}

/* the old garage and records as save n's */
static void save_adopt(int n) {
  static const char *const WHAT[2] = { "garage", "records" };
  for (int i = 0; i < 2; ++i) {
    char from[1100], to[1100];
    snprintf(from, sizeof from, "%s/%s", G.save_dir, WHAT[i]);
    snprintf(to, sizeof to, "%s/%s%d", G.save_dir, WHAT[i], n);
    if (access(from, F_OK) == 0) rename(from, to);
  }
}

static void save_open(void) {
  char path[1100];
  int slot = 0;
  snprintf(path, sizeof path, "%s/slot", G.save_dir);
  FILE *f = fopen(path, "r");
  if (f) {
    if (fscanf(f, "%d", &slot) != 1 || slot < 0 || slot > MENU_SAVES) slot = 0;
    fclose(f);
  } else {
    snprintf(path, sizeof path, "%s/garage", G.save_dir);
    if (access(path, R_OK) == 0) {
      save_adopt(1);
      slot = 1;
    }
  }
#ifdef WMMT_EGL
  /* test: the data dir's garage as this save, START straight to the maker select */
  if (getenv("WMMT_SAVE_SLOT")) {
    slot = atoi(getenv("WMMT_SAVE_SLOT"));
    save_adopt(slot);
    G.menu.save_skip = 1;
  }
#endif
  G.menu.save_slot = slot;
  if (!f && slot) save_slot_write();
}

/* what the save screen shows of each save */
static void save_scan(void) {
  int any = 0;
  for (int k = 0; k < MENU_SAVES; ++k) {
    menu_save_info *s = &G.menu.save[k];
    memset(s, 0, sizeof *s);
    memset(s->name, -1, sizeof s->name);
    char path[1100], line[256];
    snprintf(path, sizeof path, "%s/garage%d", G.save_dir, k + 1);
    FILE *f = fopen(path, "r");
    if (!f) continue;
    s->used = any = 1;
    struct stat st;
    if (fstat(fileno(f), &st) == 0) s->when = (long long)st.st_mtime;
    /* (a garage from before the cars: its one story) */
    int div = 0, bits = 0, a, b, t[11];
    while (fgets(line, sizeof line, f)) {
      if (sscanf(line, "story_div %d", &a) == 1 && a >= 0) div = a;
      if (sscanf(line, "story_bits %d", &a) == 1) bits = a & 0xfffff;
      if (sscanf(line, "cstory %d %d", &a, &b) == 2 && a >= 0) s->story += 20 * a + __builtin_popcount((unsigned)b & 0xfffff);
      if (strncmp(line, "own ", 4) == 0) s->cars++;
      name_read(line, s->name);
      if (sscanf(line, "ten %d %d %d %d %d %d %d %d %d %d %d %d", &a, &t[0], &t[1], &t[2], &t[3], &t[4], &t[5], &t[6],
                 &t[7], &t[8], &t[9], &t[10]) == 12 ||
          sscanf(line, "cten %d %d %d %d %d %d %d %d %d %d %d %d", &a, &t[0], &t[1], &t[2], &t[3], &t[4], &t[5], &t[6],
                 &t[7], &t[8], &t[9], &t[10]) == 12)
        for (int i = 0; i < 10; ++i) s->medals += t[i] == 3; /* (the ten levels': the 32-man level's result is for its title only) */
    }
    fclose(f);
    s->story += 20 * div + __builtin_popcount((unsigned)bits);
  }
  if (!any) G.menu.save_new = 1, G.menu.save_del = 0;
}

/* the save DELETE took off the save screen: its garage and records (and the save in use no
 * more, if it was) */
static void save_erase(int n) {
  static const char *const WHAT[2] = { "garage", "records" };
  for (int i = 0; i < 2; ++i) {
    char path[1100];
    snprintf(path, sizeof path, "%s/%s%d", G.save_dir, WHAT[i], n);
    remove(path);
  }
  { /* (and its cards' online keys) */
    char path[1100];
    snprintf(path, sizeof path, "%s/garage%d.keys", G.save_dir, n);
    remove(path);
  }
  { /* (and the bests in the records folder) */
    char path[1100];
    for (int b = 0; b < MENU_RANK_BOARDS; ++b) card_path(path, sizeof path, b, n), remove(path);
  }
  ghost_forget_save(n);
  if (G.menu.save_slot == n) {
    G.menu.save_slot = 0;
    save_slot_write();
  }
  fprintf(stderr, "save %d deleted\n", n);
}

/* the save chosen: loaded, or started over (the OPTION screen's choices kept) */
static void save_take(void) {
  G.menu.save_slot = G.menu.save_pick;
  G.menu.save_pick = 0;
  menu_garage_reset(&G.menu);
  if (G.menu.save_pick_new) {
    char path[1100];
    snprintf(path, sizeof path, "%s/records%d", G.save_dir, G.menu.save_slot);
    remove(path);
    for (int b = 0; b < MENU_RANK_BOARDS; ++b) card_path(path, sizeof path, b, G.menu.save_slot), remove(path);
    ghost_forget_save(G.menu.save_slot);
    free(GARAGE_KEPT), GARAGE_KEPT = NULL, GARAGE_KEPT_LEN = 0, GARAGE_KEPT_OWN = 0; /* (a new garage: no cards kept from the one loaded before) */
    garage_save();
  } else {
    garage_load();
  }
  records_load();
  save_slot_write();
  fprintf(stderr, "save %d %s\n", G.menu.save_slot, G.menu.save_pick_new ? "started over" : "loaded");
  if (getenv("MT3DX_RESAVE")) garage_save(); /* test: the garage written back at once (a load-save round trip) */
}

void app_save_dir(const char *dir) {
  snprintf(G.save_dir, sizeof G.save_dir, "%s", dir);
  net_set_save_dir(G.save_dir);
}

void app_console(void) {
  G.console = 1;
  car_hits(1);
}

void app_wide(float edge, float key_k) {
  G.edge = edge > 0 ? edge : 0;
  G.phone = G.edge > 0 && !G.console;
  anm_view(G.edge);
  hud_wide(G.edge, key_k);
  menu_wide(G.edge); /* (the menus' backs across a wide screen) */
  if (G.console && G.edge > 0) {
    hud_lift(28, 40); /* (the plate sat on the pedals, the shift gate on ◀) */
  } else if (G.edge > 0) {
    /* an iPhone's keys x1.3: the plate off the pedals, the meters off it with the pill still
     * clear of them and of the records over it, the map off the gate and the gate off ◀ */
    hud_lift_parts(32, 42, 40, 40, 25);
  }
}

void app_resize(int fb_width, int fb_height) {
  G.fb_w = fb_width;
  G.fb_h = fb_height;
  /* the 1024x768 layout is 768 high on the screen; a wider screen shows edge layout px more on each side */
  float edge = ((float)fb_width * 768.0f / (float)fb_height - 1024.0f) * 0.5f;
  if (edge < 1.0f) edge = 0;
  app_wide(edge, edge > 0 || G.key_edge > 0 ? 1.2f : 1.0f);
}

void app_key_edge(float edge) { hud_key_edge(G.key_edge = edge); }
void app_bar_keys(void) { hud_keys_overlay(G.paused ? 0.35f : 1.0f); }

/* The texture filtering, a text file save_dir/graphics (the data folder's without a save
 * folder), lines "aniso <1..16>" (the anisotropic degree: 1 off) and "lodbias <-3..3>" (mip
 * levels: negative sharper, so that the road ahead stays crisp further out); each also
 * WMMT_ANISO / WMMT_LODBIAS. Read before the programs are built (the bias goes into them). */
/* the R35 has no body parts in the arcade (no aero set, bonnet, wing, mirror or sticker: its dealership says so, and the models do not exist); a save
 * that has some from before is kept as it is, but not drawn (a bonnet that is not there is a black hole in the car) */
static int pack_no_bodyparts(int pack) { return pack >= CARDB_NPACKS || (pack >= 0 && !strncmp(CARDB_PACKS[pack], "nis_R35", 7)); } /* (nor a story rival's car) */

/* a tuned car's parts (clCarConstructParam: isTunedMufflerChange, isTunedRollCage by the card's tune power and handling): the
 * exhaust from a power level and the roll cage from a handling level (src/partdb.h, by pack), unless save_dir/graphics turns
 * them off ("exhaust 0", "rollcage 0") */
/* how much of the arcade's drop (partdb.h CAR_HEIGHT) a suspension kit gets here: the full one looked too slammed, none was too stock */
#define SUSP_DROP_SCALE 0.5f
static void tuned_parts(int pack, int power, int handling, render_params *rp) {
  int *muffler = &rp->muffler, *rollbar = &rp->rollbar;
  int in = pack >= 0 && pack < CARDB_NPACKS;
  if (getenv("WMMT_TUNE_LV")) sscanf(getenv("WMMT_TUNE_LV"), "%d %d", &power, &handling); /* test: these tune levels */
  *muffler = G.parts_exhaust && in && power >= PART_MUFFLER[pack];
  *rollbar = G.parts_rollcage && in && handling >= PART_ROLLCAGE[pack];
  rp->body_y = G.parts_susp && in && (power >= PART_SUSP_POWER[pack] || handling >= PART_SUSP_HANDLING[pack]) ? CAR_HEIGHT[pack] * SUSP_DROP_SCALE : 0.0f; /* (the suspension kit: the body lowered, by the arcade's drop times SUSP_DROP_SCALE) */
  rp->emblem = G.parts_vip && in && handling >= PART_EMBLEM[pack];
  rp->cleartail = G.parts_vip && in && handling >= PART_CLEARTAIL[pack];
  rp->glass = G.parts_vip && in && handling >= PART_SMOKE[pack] ? (handling >= PART_MACH[pack] ? 2 : 1) : 0;
}

/* a model with a roll cage at some tune (menu.c's ROLL CAGE COLOR, issue 120) */
int app_cage_pack(int pack) { return pack >= 0 && pack < CARDB_NPACKS && PART_ROLLCAGE[pack] < 99; }

static void graphics_load(const char *data_dir) {
  char path[1100], line[128];
  float bias = G.console ? -1.0f : 0; /* (the iPad as it was) */
  G.aniso = 16;
  G.parts_rollcage = G.parts_exhaust = G.parts_vip = 1;
  G.parts_susp = 1;
  snprintf(path, sizeof path, "%s/graphics", G.save_dir[0] ? G.save_dir : data_dir);
  FILE *f = fopen(path, "r");
  for (int v; f && fgets(line, sizeof line, f);) {
    float x;
    if (sscanf(line, "aniso %d", &v) == 1) G.aniso = v < 1 ? 1 : v > 16 ? 16 : v;
    if (sscanf(line, "rollcage %d", &v) == 1) G.parts_rollcage = v != 0;
    if (sscanf(line, "exhaust %d", &v) == 1) G.parts_exhaust = v != 0;
    if (sscanf(line, "vip %d", &v) == 1) G.parts_vip = v != 0;
    if (sscanf(line, "susp %d", &v) == 1) G.parts_susp = v != 0;
    if (sscanf(line, "lodbias %f", &x) == 1) bias = x;
  }
  if (f) fclose(f);
  if (getenv("WMMT_LODBIAS")) bias = (float)atof(getenv("WMMT_LODBIAS"));
  render_lod_bias(bias);
  fprintf(stderr, "graphics: aniso %d, lod bias %.2f\n", G.aniso, bias);
}

static struct { int (*begin)(int r[4]); void (*end)(void); } BUSY;
void app_busy_hook(int (*begin)(int r[4]), void (*end)(void)) { BUSY.begin = begin, BUSY.end = end; }

#ifndef FURA_LITE
/* dlc_on_work: the page of packs being installed, 15 times a second, once it takes longer than a moment */
static int dlc_busy(void) {
  static double from, last;
  const double t = now_ms();
  int r[4];
  if (!dlc_work()->ticks) from = t;
  if (!BUSY.begin || t - last < 66.0 || (G.menu.dlc_page != MENU_DLC_WORK && t - from < 300.0) || !BUSY.begin(r)) return 0;
  const float e = fmaxf(0.0f, ((float)r[2] * 768.0f / (float)r[3] - 1024.0f) * 0.5f);
  const int other = fabsf(e - G.edge) > 1.0f; /* (the Switch tells the screen's shape only after app_init) */
  if (other) anm_view(e), hud_wide(e, 1.2f), menu_wide(e);
  glDisable(GL_SCISSOR_TEST);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glViewport(r[0], r[1], r[2], r[3]);
  menu_dlc_page_draw(MENU_DLC_WORK, G.hud.screen_w, G.hud.screen_h);
  BUSY.end();
  if (other) anm_view(G.edge), hud_wide(G.edge, G.edge > 0 ? 1.2f : 1.0f), menu_wide(G.edge);
  glViewport(0, 0, G.fb_w, G.fb_h); /* (the menus' frame this may be in the middle of goes on) */
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  last = now_ms();
  return 1;
}
#endif

int app_init(const char *data_dir, int fb_width, int fb_height, float screen_w, float screen_h) {
  char path[1100];
  G.fb_w = fb_width;
  G.fb_h = fb_height;
  graphics_load(data_dir); /* (the texture filtering: save_dir/graphics, before the programs are built) */
  if (render_init() != 0 || hud_gl_init() != 0) {
    snprintf(G.error, sizeof G.error, "shader setup failed");
    return -1;
  }
  /* a phone of today's (app_console) can afford the road ahead sharp: trilinear and 16x
   * anisotropic filtering */
  if (G.console) render_aniso(getenv("WMMT_ANISO") ? (float)atoi(getenv("WMMT_ANISO")) : G.aniso); /* (WMMT_ANISO=1: off) */
  snprintf(G.data_dir, sizeof G.data_dir, "%s", data_dir);
  if (!G.save_dir[0]) snprintf(G.save_dir, sizeof G.save_dir, "%s", data_dir);
  if (getenv("MT3DX_FILE_LIST")) app_file_list(1);
  net_set_save_dir(G.save_dir);
  if (!G.save_dir[0]) snprintf(G.save_dir, sizeof G.save_dir, "%s", data_dir);
  bind_load(G.save_dir); /* the keys and buttons (bind.h), the defaults without a file */
  ffb_load(G.save_dir); /* the wheel's device and forces (ffb.h) */
  {
    char look[1100];
    snprintf(look, sizeof look, "%s/look.txt", G.save_dir); /* the cars' look, tuned in it (render.h render_look) */
    render_look_load(getenv("WMMT_LOOK") ? getenv("WMMT_LOOK") : look); /* (WMMT_LOOK: another file, for the tests) */
  }
  /* and the 3D multisampled in half floats, with a bloom over the lights (a file hq_off in
   * the data folder, or WMMT_NO_HQ, for the frame times without, to compare) */
  snprintf(path, sizeof path, "%s/hq_off", G.data_dir);
  if (G.console && !getenv("WMMT_NO_HQ") && access(path, F_OK) != 0) {
    /* (hq_2x: 2x MSAA, to weigh against the 4x) */
    snprintf(path, sizeof path, "%s/hq_2x", G.data_dir);
    /* (and the OPTION screen's ANTI-ALIASING 2X, save_dir/option's 13th: from this start) */
    int aa_mode, rs_step;
    options_peek_gfx2(&aa_mode, &rs_step);
    int ms2 = access(path, F_OK) == 0 || aa_mode == 1;
    /* (hq_blits: the multisampled buffers resolved by blits, not rendered into textures) */
    snprintf(path, sizeof path, "%s/hq_blits", G.data_dir);
    if (access(path, F_OK) == 0) render_hq_blits();
    G.hq_on = render_hq(aa_mode == 0 ? 1 : ms2 ? 2 : 4, 0.6f); /* (1: no multisampling) */
    render_hq_scale(MENU_RSCALE[rs_step]);
    G.hq_bloom = -1; /* (hq_apply hands render_hq the switches whatever they are) */
    /* the race's ambient occlusion only with a file ssao_on or the OPTION screen's SSAO (its
     * 20 ms on the Mi 6 cost the 60 fps; hq_apply) */
    snprintf(path, sizeof path, "%s/ssao_on", G.data_dir);
    if (access(path, F_OK) == 0) render_ssao(1.0f), G.hq_ssao_made = 1;
    gpu_lost_load();
    if (getenv("WMMT_HQ_LEVEL")) G.gov_level = G.gov_floor = render_hq_level(atoi(getenv("WMMT_HQ_LEVEL")));
  }
  /* what a texture's or a buffer's first draw costs on this GPU, each way, for perf.log */
  char test[1200];
  render_selftest(test, sizeof test);
  perf_file();
  if (G.perf) {
    fprintf(G.perf, "%s (%s)\n", test, PORT_BUILD);
    fflush(G.perf);
  }
  pthread_mutex_init(&G.load_mx, NULL);
  pthread_cond_init(&G.load_cv, NULL);
  /* the time zone of the last race (the map the menus load first) and whether there is a night */
  snprintf(path, sizeof path, "%s/timezone", G.save_dir);
  FILE *tz = fopen(path, "r");
  int zone = tz ? fgetc(tz) == '1' : 0;
  if (tz) fclose(tz);
  G.extras_city = -1;
  city_path(path, sizeof path, "", CAR_TOKYO, 1, "wpk");
  int zones = access(path, R_OK) == 0 ? 2 : 1;
  if (zone >= zones) zone = 0;
  /* the street lights' sprites (their points come by city, extras_open) */
  if (lights_load(data_dir) != 0) fprintf(stderr, "no lights.wpk/lights.bin, no street lights\n");
  /* the course goes up to GL a little each frame while the maker logos play (app_frame) */
  G.hd_maps = G.hq_on && options_peek(7, 1); /* (the HD TEXTURES: hq_apply after the menus' options) */
  if (track_open(CAR_TOKYO, zone) != 0) {
    /* the error names the pack that failed (it named the night one whatever the zone); the
     * other time zone's map, when there is one, stands in */
    city_path(path, sizeof path, "", CAR_TOKYO, zone, "wpk");
    load_error(path);
    fprintf(stderr, "%s\n", G.error);
    if (zones < 2 || track_open(CAR_TOKYO, !zone) != 0) return -1;
    zone = !zone;
    G.error[0] = 0;
  }
  snprintf(path, sizeof path, "%s/fd3s.wpk", data_dir);
  if (wpk_load(&G.fd3s, path) != 0) {
    load_error(path);
    return -1;
  }
  G.fd3s.two_sided = 1;
  snprintf(path, sizeof path, "%s/minicourse.wpk", data_dir);
  if (wpk_load(&G.mini, path) == 0) G.mini.two_sided = 1;
  else fprintf(stderr, "no %s, no 3D map on the course selects\n", path);
  { /* its objects (minicourse.names, a line each): a pack from before the story's cards has fewer than the header names */
    snprintf(path, sizeof path, "%s/minicourse.names", data_dir);
    FILE *f = fopen(path, "rb");
    int c, lines = 0;
    while (f && (c = fgetc(f)) != EOF) lines += c == '\n';
    if (f) fclose(f);
    G.mini_objects = lines;
    if (lines < MINI_OBJECTS) fprintf(stderr, "minicourse: %d of %d objects (data from before the story select's map: run the setup again)\n", lines, MINI_OBJECTS);
  }
  snprintf(path, sizeof path, "%s/aura.wpk", data_dir);
  if (wpk_load(&G.aura, path) == 0) G.aura.two_sided = 1;
  else fprintf(stderr, "no %s, no aura round the car\n", path);
  stagefx_init(data_dir); /* (the planes, trains, airships and boats going by: data/stagefx/) */
  static const char *const TRAFFIC_FILE[CAR_TRAFFIC_MODELS] = { "nze121", "kzh100g", "truck", "rc2" };
  for (int k = 0; k < CAR_TRAFFIC_MODELS; ++k) {
    snprintf(path, sizeof path, "%s/traffic/%s.wpk", data_dir, TRAFFIC_FILE[k]);
    if (wpk_load(&G.traffic[k], path) == 0) G.traffic[k].two_sided = 1;
    else fprintf(stderr, "no %s, that traffic car is not drawn\n", path);
  }
  if (car_init(data_dir, G.error, sizeof G.error) != 0) return -1;
  hud_init(&G.hud, screen_w, screen_h);
  snprintf(path, sizeof path, "%s/nameplate", G.save_dir);
  hud_plate_config(path);
  if (hud_load(data_dir) != 0) fprintf(stderr, "hud.bin missing, gauges off\n");
  music_scan();
  if (snd_init(data_dir) != 0) fprintf(stderr, "some sound files are missing\n");
  /* GroundRange, ShortBuildRange, LongBuildRange from c1_daytime.lua (ground a little
   * further than the arcade's 4000 so the road ahead never pops in) */
  G.rp.range[WPK_GROUND] = 5000.0f;
  G.rp.range[WPK_SHORT] = 7000.0f;
  G.rp.range[WPK_LONG] = 10000.0f;
  G.rp.lamps_on = 1; /* the race's cars: clCarConstructParam mode 0 (3 the official machine) */
  G.rp.race_wheels = 1; /* (their wheels' race models, issue 145) */
  G.rp.no_gloss = getenv("WMMT_NO_GLOSS") != NULL; /* test: the maps without their reflections */
  G.no_over = getenv("WMMT_NO_OVERHEAD") != NULL;
  G.no_sharp = getenv("WMMT_NO_SHARPEN") != NULL;
  G.ao_test = getenv("WMMT_AO") ? atoi(getenv("WMMT_AO")) != 0 : -1;
  if (G.phone) {
    G.rp.range[WPK_GROUND] = 4000.0f;
    G.rp.range[WPK_SHORT] = 4500.0f;
    G.rp.range[WPK_LONG] = 6500.0f;
    G.rp.no_gloss = G.no_over = G.no_sharp = 1;
    G.low_memory = 1;
    wpk_tex_half(1); /* the maps' textures alone were 153 MB of its 512 */
  }
  if (G.console) {
    /* GPU and memory to spare: the maps drawn much further (the arcade's own long range) */
    G.rp.range[WPK_GROUND] = 9000.0f;
    G.rp.range[WPK_SHORT] = 12000.0f;
    G.rp.range[WPK_LONG] = 18000.0f;
  }
  memcpy(G.range_base, G.rp.range, sizeof G.range_base); /* (DRAW DISTANCE scales these at a race's start) */
  G.view_far = 20000.0f;
  if (anm_load(data_dir) != 0) {
    snprintf(G.error, sizeof G.error, "cannot load %s/menu.bin", data_dir);
    return -1;
  }
#ifndef FURA_LITE
  {
    const char *env_dlc = getenv("MT3DX_DLC_DIR");
    char dlc_dir[1100];
    if (env_dlc && *env_dlc) snprintf(dlc_dir, sizeof dlc_dir, "%s", env_dlc);
    else {
      /* Strip last component of G.data_dir so Android Scoped Storage FUSE never sees "/../" */
      snprintf(dlc_dir, sizeof dlc_dir, "%s", G.data_dir);
      size_t dl = strlen(dlc_dir);
      while (dl > 1 && (dlc_dir[dl - 1] == '/' || dlc_dir[dl - 1] == '\\')) dlc_dir[--dl] = 0;
      char *sl = strrchr(dlc_dir, '/');
      char *bsl = strrchr(dlc_dir, '\\');
      if (bsl && (!sl || bsl > sl)) sl = bsl;
      if (sl) snprintf(sl + 1, sizeof(dlc_dir) - (size_t)(sl + 1 - dlc_dir), "dlc");
      else snprintf(dlc_dir, sizeof dlc_dir, "%s/../dlc", G.data_dir);
    }
    dlc_on_work(dlc_busy);
    dlc_init(dlc_dir, G.save_dir); /* (new archives are unpacked: here, where the menus' pictures are loaded for the page that shows it) */
  }
  car_packs_load(); /* (before the menus and the garage) */
#endif
  if (getenv("MT3DX_ANM_LIST")) { /* test: the arcade ids of the pictures the named animations use (comma-separated) */
    char names[512];
    snprintf(names, sizeof names, "%s", getenv("MT3DX_ANM_LIST"));
    for (char *n = strtok(names, ","); n; n = strtok(NULL, ",")) {
      int a = anm_find(n), sp[256], c = a >= 0 ? anm_sprites(a, sp, 256) : 0;
      fprintf(stderr, "anm %s (%d frames):", n, a >= 0 ? anm_frames(a) : -1);
      for (int i = 0; i < c; ++i) fprintf(stderr, " %d", anm_sprite_id(sp[i]));
      fprintf(stderr, "\n");
    }
  }
  menu_init(&G.menu);
#ifndef FURA_LITE
  menu_dlc_page(&G.menu);
#endif
  { /* Maxi 3's and 3DX's menu music, for MENU MUSIC: all four tracks, or no row (a data folder from before 1.2.4) */
    static const char *const F[4] = { "wm3DX_sys_01_ent", "wm3DX_sys_02_sel", "sys_01", "sys_02" };
    int have = 0;
    for (int i = 0; i < 4; ++i) {
      FILE *f;
      snprintf(path, sizeof path, "%s/sound/bgm/%s.ogg", G.data_dir, F[i]);
      if ((f = fopen(path, "rb"))) have++, fclose(f);
    }
    G.menu.menu_music_have = have == 4;
  }
  ranking_load(); /* the machine time attack ranking (save_dir/ranking) */
  ghost_init(G.data_dir, G.save_dir); /* (before a save is loaded: a card's class counts its Maxi Coins) */
  save_open();
  for (int k = 4; k >= 0; --k) /* (ANISOTROPIC FILTERING's default: save_dir/graphics's aniso, the nearest step at or under it) */
    if (MENU_ANISO[k] <= G.aniso) { G.menu.aniso = k; break; }
  G.options_global = options_load();
  G.menu.aniso_row = G.console;
  if (getenv("MT3DX_ALLOUT")) G.menu.all_out = atoi(getenv("MT3DX_ALLOUT")) != 0; /* (a test: GO ALL OUT for this run) */
  if (getenv("MT3DX_TIMER")) G.menu.timer_on = G.menu.vs.timer_on = atoi(getenv("MT3DX_TIMER")) != 0; /* (a test: TIME LIMIT for this run, 0 off, the versus' too) */
  if (getenv("MT3DX_VSTRAFFIC")) { /* (a test: a versus host's traffic for this run: 0 off, else its density + 1) */
    int t = atoi(getenv("MT3DX_VSTRAFFIC"));
    G.menu.vs.traffic_on = t > 0, G.menu.vs.density = t > 0 && t <= CAR_DENSITIES ? t - 1 : CAR_DENSITY_ARCADE;
  }
  if (getenv("MT3DX_STORY_TEST")) G.menu.story_test = atoi(getenv("MT3DX_STORY_TEST")) % 11;
  G.menu.hq_rows = G.hq_on;
  G.gov_mali = G.hq_on && render_is_mali() && !getenv("MT3DX_MALI_STEPS");
  G.menu.dynres_row = !G.gov_mali;
  G.menu.res_row = !G.hq_on && !G.console; /* (an iPad's, an iPhone's: res_phone) */
  G.menu.res_phone = G.edge > 0;
  hq_apply();
  garage_load();
  records_load();
  G.menu.zone = zone;
  G.menu.zones = zones;
  G.race_model = &G.fd3s;
  G.rival = G.rival_env = -1;
  /* the versus: the server last used, this app's id there (fresh each start) */
  if (getenv("MT3DX_VS_AI")) {
    int d = atoi(getenv("MT3DX_VS_AI"));
    if (d >= 1 && d <= 5) G.menu.vs.ai_driver = d;
  }
  vs_ip_load();
  online_load();
  G.menu.vs.ramp = 6; /* WANGAN_OUT_13 */
  G.menu.vs.km = getenv("MT3DX_VSKM") ? atoi(getenv("MT3DX_VSKM")) : 13;  /* as the arcade's getJoinDist (MT3DX_VSKM: a test's shorter race) */
  G.vs_id = net_random32(); /* (the player's id for the lobby: not guessable) */
  if (!G.vs_id) G.vs_id = 1;
#ifdef WMMT_EGL
  if (getenv("WMMT_RIVAL")) G.rival = G.rival_env = atoi(getenv("WMMT_RIVAL")); /* test: race this RIVALDB rival */
#endif
  G.in_menu = 1;
  fprintf(stderr, "GL %s | %s | tex %u batches %u chunks %u | menu ready\n",
          (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION),
          G.track.n_tex, G.track.n_batch, G.track.n_chunk);
  return 0;
}

static void split_viewport_ex(int n, int p, int tabletop, int fb_w, int fb_h, int *vx, int *vy, int *vw, int *vh, int *rot_deg);
static float local_key_k(int rw, int rh, int n_players);
static int local_watch(void);
static int local_views(void);
static void local_seats_open(void);
static void local_rules(void);
#ifndef FURA_LITE
static int local_result_page(void);
#endif

/* Multi-touch pointer routing table for Local Multiplayer split-screen (up to 16 simultaneous fingers). */
static struct { void *id; int seat; } LOCAL_PTR[16];

static int local_ptr_find(void *id) {
  for (int i = 0; i < 16; ++i)
    if (LOCAL_PTR[i].id == id) return i;
  return -1;
}

static void local_ptr_clear(void) {
  memset(LOCAL_PTR, 0, sizeof LOCAL_PTR);
}

/* the seat 1P's controls work in the local modes' menus: its own, then each CPU's whose car is still to choose (CPU CARS: CHOOSE) */
static int local_pick_seat(void) {
  if (G.local_phase != 1 || (!G.local_cpu[0] && !G.local_menu[0].local_done)) return 0;
  for (int p = 0; p < G.local_n; ++p)
    if (G.local_cpu[p] && !G.local_menu[p].local_done) return p;
  return 0;
}
/* the seat view p shows in the menus: its own, or 1P's a CPU's that has no view of its own while 1P chooses for it */
static int local_seat_shown(int p) {
  const int pick = local_pick_seat();
  return !p && pick >= local_views() ? pick : p;
}
/* car p of the race is on a view, or the Free Cam's (a race of 4 shows each, or may at any time) */
static int local_seen(int p) { return G.local_n <= 4 || (freecam_active() ? p == freecam_car() : p < local_views()); }
/* the local modes' menus at the full screen, one seat's (local_pick_seat), not a view for each */
static int local_menu_full(void) { return G.local_phase >= 1 && G.local_phase <= 3 && (G.local_full_1p || G.local_cpu[0]); } /* (seat 0 a CPU: nobody plays) */
/* the Free Cam has the controls (a spectator's stays up under the pause menu) */
static int freecam_input(void) { return freecam_active() && !(G.local_phase != 0 && (G.local_paused || G.local_phase == 5)); }
#ifdef FURA_LITE
static int tr_touch(void *id, int phase, float x, float y) { (void)id, (void)phase, (void)x, (void)y; return 0; }
static int tr_act(int act) { (void)act; return 0; }
static int tr_input(int kind, int code, int down) { (void)kind, (void)code, (void)down; return 0; }
#else
static int tr_touch(void *id, int phase, float x, float y);
static int tr_act(int act);
static int tr_input(int kind, int code, int down);
#endif
static void local_pause_open(int by) {
  G.local_paused = 1;
  G.local_pause_by = by;
  menu_pause_open_local(&G.menu, 0, by);
  snd_quiet();
}
static int pad_played, pad_gone; /* the last thing used was a pad; a pad went (its slot + 1): pad_gone_pause */
/* a pad is used in a split view: that view's touch keys go, till a finger is on it (app_touch) */
static void local_pad_used(int p) {
  if (app_local_split() && G.local_phase == 4 && p >= 0 && p < local_views()) G.local_hud[p].hide_touch_keys = 1;
}
void app_touch(void *id, int phase, float x, float y) {
  if (tr_touch(id, phase, x, y)) return;
  if (phase == TOUCH_BEGAN) pad_played = 0;
  if (phase == TOUCH_BEGAN && G.local_phase == 4 && bench_stop()) return; /* (nobody plays: no pause key to tap) */
  if (!G.in_menu && G.menu.ending == 2) { /* the ending: a tap skips to its logo */
    if (phase == TOUCH_BEGAN) G.menu.ending_skip |= G.menu.ending_t < MENU_ENDING_SKIP;
    return;
  }
#ifndef FURA_LITE
  if (local_result_page()) {
    if (phase == TOUCH_BEGAN) G.local_load_skip = 1;
    for (int p = 0; phase == TOUCH_ENDED && p < local_views(); ++p) hud_touch(&G.local_hud[p], id, phase, x, y); /* (a pedal held till now) */
    return;
  }
#endif
  if (freecam_input()) { /* the Free Cam's sticks and pills */
    freecam_touch(id, phase, x, y);
    return;
  }
  if (G.local_phase != 0 && (G.local_paused || G.local_phase == 5)) {
    menu_touch(&G.menu, id, phase, x, y);
    for (int p = 0; phase == TOUCH_ENDED && p < local_views(); ++p) hud_touch(&G.local_hud[p], id, phase, x, y); /* (a pedal held as the pause came) */
    return;
  }
  if (G.local_phase == 6) {
    if (phase == TOUCH_BEGAN) G.local_load_skip = 1;
    return;
  }
  if (local_menu_full()) { /* (NPC Versus, or one player at the full screen) */
    const int seat = local_pick_seat();
    if (!G.local_cpu[seat] || G.local_phase < 3) menu_touch(&G.local_menu[seat], id, phase, x, y);
    else if (phase == TOUCH_BEGAN && G.local_cpu_tune_t > 1) G.local_cpu_tune_t = 1; /* (as OK: app_input_p) */
    return;
  }
  if (G.local_phase >= 1 && G.local_phase <= 4 && !G.local_paused && !(G.local_phase == 4 && G.local_full_1p)) {
    /* Convert global layout coords (x from -G.edge..1024+G.edge, y from 0..768) to top-left screen pixels */
    float px = (x + G.edge) * (float)G.fb_h / 768.0f;
    float py = y * (float)G.fb_h / 768.0f;
    /* Tabletop shared center || Pause button during race */
    if (G.local_phase == 4 && G.menu.local_tabletop && phase == TOUCH_BEGAN) {
      float mdim = (float)(G.fb_w < G.fb_h ? G.fb_w : G.fb_h);
      float btn = mdim * 0.068f;
      if (btn < 40.0f) btn = 40.0f;
      if (btn > 58.0f) btn = 58.0f;
      if (fabsf(px - 0.5f * (float)G.fb_w) <= btn * 0.75f && fabsf(py - 0.5f * (float)G.fb_h) <= btn * 0.75f) {
        local_pause_open(1);
        return;
      }
    }
    int slot = local_ptr_find(id);
    int seat = -1;
    if (phase == TOUCH_BEGAN) {
      for (int p = 0; p < local_views(); ++p) {
        int vx, vy, vw, vh, rot;
        split_viewport_ex(local_views(), p, G.menu.local_tabletop, G.fb_w, G.fb_h, &vx, &vy, &vw, &vh, &rot);
        int ty0 = G.fb_h - (vy + vh);
        if (px >= (float)vx && px < (float)(vx + vw) && py >= (float)ty0 && py < (float)(ty0 + vh)) {
          seat = p;
          break;
        }
      }
      if (seat < 0) return;
      if (slot < 0) {
        for (int i = 0; i < 16; ++i)
          if (!LOCAL_PTR[i].id) { slot = i; break; }
      }
      if (slot >= 0) LOCAL_PTR[slot].id = id, LOCAL_PTR[slot].seat = seat;
    } else {
      if (slot < 0) return;
      seat = LOCAL_PTR[slot].seat;
      if (phase == TOUCH_ENDED) LOCAL_PTR[slot].id = NULL;
    }
    if (seat < 0 || seat >= local_views()) return;
    const int shown = local_seat_shown(seat);
    if (G.local_phase == 4 && G.local_cpu[0]) { /* (nobody plays: no view has a pause key) */
      if (phase == TOUCH_BEGAN) local_pause_open(1);
      return;
    }
    if (G.local_phase == 4 && phase == TOUCH_BEGAN && !G.local_cpu[shown]) G.local_hud[seat].hide_touch_keys = 0;
    if (G.local_cpu[shown] && (G.local_phase > 2 || (phase == TOUCH_BEGAN && shown != local_pick_seat()))) return;
    int vx, vy, vw, vh, rot;
    split_viewport_ex(local_views(), seat, G.menu.local_tabletop, G.fb_w, G.fb_h, &vx, &vy, &vw, &vh, &rot);
    int ty0 = G.fb_h - (vy + vh);
    float nx = (px - (float)vx) / (float)vw;
    float ny = (py - (float)ty0) / (float)vh;
    float su = nx, sv = ny;
    if (rot == 180) { su = 1.0f - nx; sv = 1.0f - ny; }
    else if (rot == 90) { su = 1.0f - ny; sv = nx; }
    else if (rot == -90) { su = ny; sv = 1.0f - nx; }
    int rw = (rot == 90 || rot == -90) ? vh : vw;
    int rh = (rot == 90 || rot == -90) ? vw : vh;
    float orig_edge = G.edge;
    if (G.local_phase == 4) {
      float v_edge = ((float)rw * 768.0f / (float)rh - 1024.0f) * 0.5f;
      if (v_edge > -1.0f && v_edge < 1.0f) v_edge = 0.0f;
      float lx = -v_edge + su * (1024.0f + 2.0f * v_edge);
      float ly = sv * 768.0f;
      hud_wide(v_edge, local_key_k(rw, rh, local_views()));
      hud_touch(&G.local_hud[seat], id, phase, lx, ly);
      hud_wide(orig_edge, orig_edge > 0 ? 1.2f : 1.0f);
    } else {
      int mv_w = rw, mv_h = rh;
      float ly_px = sv * (float)rh;
      if (rw * 3 < rh * 4) {
        mv_h = (rw * 3) / 4;
        ly_px -= 0.5f * (float)(rh - mv_h);
      }
      float v_edge = ((float)mv_w * 768.0f / (float)mv_h - 1024.0f) * 0.5f;
      if (v_edge < 1.0f) v_edge = 0.0f;
      float lx = -v_edge + su * (1024.0f + 2.0f * v_edge);
      float ly = (ly_px / (float)mv_h) * 768.0f;
      menu_wide(v_edge);
      hud_wide(v_edge, 1.0f);
      menu_touch(&G.local_menu[shown], id, phase, lx, ly);
      menu_wide(orig_edge);
      hud_wide(orig_edge, orig_edge > 0 ? 1.2f : 1.0f);
    }
    return;
  }
  if (G.local_phase == 4) { /* (NPC Versus, or one player at the full screen: the race's own keys) */
    hud_touch(&G.local_hud[0], id, phase, x, y);
    return;
  }
  if (G.in_menu || G.paused || (G.menu.finish && phase == TOUCH_BEGAN))
    menu_touch(&G.menu, id, phase, x, y);
  else
    hud_touch(&G.hud, id, phase, x, y); /* (over the result, letting go of the pedals) */
  if (G.hud.filt_dirty) { /* (the tuning panel was clicked: the options take its values) */
    G.hud.filt_dirty = 0;
    G.menu.filter_on = G.hud.filt_on, G.menu.filter_smooth = G.hud.filt_smooth, G.menu.filter_counter = G.hud.filt_counter;
    G.menu.garage_changed = 1;
  }
}

void app_menu_action(int act) {
  if (tr_act(act)) return;
  if (act == MENU_ACT_BACK && bench_stop()) return;
  if (!G.in_menu && G.menu.ending == 2) { /* the ending: OK skips to its logo, as a tap does */
    if (act == MENU_ACT_OK) G.menu.ending_skip |= G.menu.ending_t < MENU_ENDING_SKIP;
    return;
  }
  if (G.in_menu || G.paused || G.menu.finish) menu_action(&G.menu, act);
}

float app_speed_kmh(void) { return G.car.speed * 3.6f; } /* (the harness's cruise: MT3DX_AUTODRIVE_KMH) */
int app_racing(void) {
  if (G.local_phase != 0) return G.local_phase == 4 && !G.local_paused && !freecam_active();
  return !G.in_menu && !G.paused && !G.menu.finish && !(G.menu.ending == 2) && !freecam_active();
}
int app_panel_open(void) { return G.hud.tune_open || G.hud.phys; } /* (the F5 steering filter or F4 physics panel over the race: the PC player shows the pointer) */
int app_fullscreen(void) { return G.menu.fullscreen; }
void app_set_fullscreen(int on) {
  if (G.menu.fullscreen == (on != 0)) return;
  G.menu.fullscreen = on != 0;
  G.menu.garage_changed = 1; /* (the options are saved) */
}
void app_toggle_fullscreen(void) { app_set_fullscreen(!G.menu.fullscreen); }
void app_window_row(int on) { G.menu.win_row = on != 0; }
void app_aspect_row(int on) { G.menu.aspect_row = on != 0; }
int app_aspect(void) { return G.menu.aspect; }
void app_loader_row(int on) { G.menu.loader_row = on != 0; }
void app_pc_row(int on) { G.menu.pc_row = on != 0; }
void app_pc_api_set(int api) { /* (the player's fallback after a crash on Vulkan, issue 80: the GRAPHICS API it now runs on, saved) */
  if (api < 0 || api >= MENU_PC_APIS || G.menu.pc_api == api) return;
  G.menu.pc_api = api;
  options_save();
}
int app_pc_pace(void) { return G.menu.pc_pace; }
int app_pc_log(void) { return G.menu.pc_log; }
int app_vsync_off(void) { return bench_free() || G.menu.no_vsync; }
int app_fps_cap(void) {
  if (bench_free()) return 1000; /* (with no vsync the rate the desktop player holds: more than there will be) */
  static const int CAP[MENU_FPS_CAPS] = { 0, 60, 75, 90, 120, 144, 165, 240 };
  return G.menu.fps_cap > 0 && G.menu.fps_cap < MENU_FPS_CAPS ? CAP[G.menu.fps_cap] : 0;
}
int app_audio_frames(void) { return G.menu.audio_lat == 2 ? 512 : G.menu.audio_lat == 1 ? 1024 : 2048; }
void app_firewall_row(int on) { G.menu.fw_row = on != 0; }
void app_frame_lock_row(int on) { G.menu.fps_row = on != 0; }
const int MENU_OUT_PCT[MENU_OUT_SCALES] = { 100, 90, 80, 75, 67, 50 };
void app_out_row(int on) { G.menu.out_row = on != 0; }
int app_out_pct(void) { return G.menu.out_scale > 0 && G.menu.out_scale < MENU_OUT_SCALES ? MENU_OUT_PCT[G.menu.out_scale] : 100; }
int app_frame_lock(void) { return G.menu.fps_row && G.menu.lock60; }
/* the refresh rate the Android player asks the system for: 60 with the lock; with smooth motion on and no lock a high one, since a phone that is left to choose often holds a game to 60 Hz
 * whatever its screen can do (a "High" setting is only a ceiling, and some makers keep games to 60) and smooth motion is then never chosen (issue 36); 0 leaves it to the system */
int app_frame_pref(void) { return !G.menu.fps_row ? 0 : G.menu.lock60 ? 60 : G.menu.smooth_on ? 120 : 0; }
int app_black_level(void) { return G.menu.black_lv; }
/* the pad's rumble now (haptic.c): nothing outside a running race */
void app_rumble(float *low, float *high) {
  *low = *high = 0.0f;
  if (G.car.race.play_state == 2 && G.car.race.countdown <= 0.0f && app_racing()) haptic_get(low, high);
}

void app_rumble_p(int player, float *low, float *high) {
  *low = *high = 0.0f;
  if (G.local_phase == 4) {
    if (player >= 0 && player < G.local_n && !G.local_paused &&
        G.local_car[player].race.play_state == 2 && G.local_car[player].race.countdown <= 0.0f && !G.local_car[player].race.over)
      haptic_get_p(player, low, high);
    return;
  }
  if (player == 0) app_rumble(low, high);
}

int app_p1_input_mode(void) { return G.menu.pad_only ? APP_P1_PAD_ONLY : G.menu.local_p1_input; }
int app_local_active(void) { return G.local_phase != 0; }
int app_local_split(void) { return G.local_phase != 0 && !G.local_full_1p; }

void app_pad_only(int on) {
  G.menu.pad_only = on != 0;
  if (on) G.menu.local_p1_input = APP_P1_PAD_ONLY;
}

void app_tabletop_default(int on) {
  G.menu.local_tabletop = on != 0;
}

void app_pad_pair_row(int on) { G.menu.pad_pair_row = on != 0; }

int app_pad_pair_req(int *min_players, int *max_players) {
  if (!G.menu.pad_pair_req) return 0;
  G.menu.pad_pair_req = 0;
  if (min_players) *min_players = G.menu.pad_pair_min > 0 ? G.menu.pad_pair_min : 1;
  if (max_players) *max_players = G.menu.pad_pair_max > 0 ? G.menu.pad_pair_max : 4;
  return 1;
}

void app_dlc_pick_row(int on) { G.menu.dlc_pick_row = on != 0; }

int app_dlc_pick_req(void) {
  if (!G.menu.dlc_pick_req) return 0;
  G.menu.dlc_pick_req = 0;
  return 1;
}

#ifdef FURA_LITE
void app_dlc_import_path(const char *path, int more) { (void)path; (void)more; }
int app_dlc_importing(void) { return 0; }
#else
/* The packs chosen for IMPORT, one after the other: the game goes on drawing between them. They are read (dlc_scan) once, after the last one. */
static struct {
  char **path;
  int n, at;   /* those given so far, and the next one's place */
  int more;    /* those still to come (a phone copies them one by one) */
  int ok, bad;
  int told;    /* frames since the next one could start, or another was given: the page is on the screen, and the list whole (a PC gives a file a frame) */
  char why[96]; /* the first that failed, and its reason */
} IMP;
void app_dlc_import_path(const char *path, int more) {
  if (!IMP.n) dlc_work_begin();
  IMP.told = 0;
  dlc_work_add(path ? path : "", more);
  char **all = realloc(IMP.path, (size_t)(IMP.n + 1) * sizeof *all);
  if (all) IMP.path = all, all[IMP.n++] = strdup(path ? path : "");
  else IMP.bad++;
  IMP.more = more;
}
int app_dlc_importing(void) { return IMP.at < IMP.n; }

/* the line under the list, with what the game has no place for */
void app_dlc_limits(char *s, unsigned long n) {
  const int cars = car_packs_on();
  const size_t at = strlen(s);
  if (cars > CARDLC_MAX) snprintf(s + at, n - at, ". ONLY %d CARS FIT: %d LEFT OUT, SWITCH SOME OFF", CARDLC_MAX, cars - CARDLC_MAX);
}

static void dlc_import_step(void) {
  if (!IMP.n || !G.in_menu || (G.menu.screen != MENU_DLC && G.menu.screen != MENU_EXTRAS && G.menu.screen != MENU_START)) return; /* (as car_packs_watch: no car is on show there) */
  menu_state *m = &G.menu;
  char *s = m->dlc_status;
  m->dlc_confirm = 0;
  if (IMP.at < IMP.n || IMP.more) {
    m->dlc_page = MENU_DLC_WORK;
    if (IMP.at == IMP.n || IMP.told++ < (IMP.more ? 5 : 1)) return;
    const char *path = IMP.path[IMP.at], *name = path;
    for (const char *c = path; *c; ++c)
      if (*c == '/' || *c == '\\') name = c + 1;
    app_car_packs_free();
    const char *why = dlc_import_file(path);
    if (!why) IMP.ok++;
    else if (!IMP.bad++) snprintf(IMP.why, sizeof IMP.why, "%.40s%s%s", name, *name ? " IS " : "", why);
    free(IMP.path[IMP.at]);
    IMP.path[IMP.at++] = NULL;
    IMP.told = 0;
    return;
  }
  app_car_packs_free();
  dlc_scan();
  menu_dlc_page(m);
  m->dlc_row = 0;
  if (!IMP.bad) snprintf(s, sizeof m->dlc_status, "%d PACK%s IMPORTED (%d INSTALLED)", IMP.ok, IMP.ok == 1 ? "" : "S", dlc_count());
  else {
    snprintf(s, sizeof m->dlc_status, "%d OF %d IMPORTED. %s", IMP.ok, IMP.ok + IMP.bad, IMP.why);
    if (IMP.bad > 1) snprintf(s + strlen(s), sizeof m->dlc_status - strlen(s), ", AND %d MORE FAILED", IMP.bad - 1);
  }
  app_dlc_limits(s, sizeof m->dlc_status);
  fprintf(stderr, "dlc: %s\n", s);
  free(IMP.path);
  memset(&IMP, 0, sizeof IMP);
}
#endif

static void sync_hood_bounds(const wpk_scene *model) {
  float max_y = 13.0f, max_z = 22.0f;
  if (model && model->batches && model->n_batch > 0) {
    max_y = 0.0f;
    max_z = 0.0f;
    for (uint32_t i = 0; i < model->n_batch; ++i) {
      if (model->batches[i].hi[1] > max_y) max_y = model->batches[i].hi[1];
      if (model->batches[i].hi[2] > max_z) max_z = model->batches[i].hi[2];
    }
    if (max_y < 8.0f) max_y = 13.0f;
    if (max_z < 10.0f) max_z = 22.0f;
  }
  car_hood_bounds(max_y, max_z);
}

#ifdef FURA_LITE
void app_cam_dist_cycle(void) {}
void app_cinematic_toggle(void) {}
#else
void app_cam_dist_cycle(void) {
  if (bench_on()) return;
  static const char *const DIST_TOAST[4] = {
    "CAM DIST: NEAR (ARCADE)",
    "CAM DIST: MEDIUM",
    "CAM DIST: FAR",
    "CAM DIST: HIGH"
  };
  int d = (chase_dist_eff() + 1) & 3;
  G.menu.chase_dist_cam[G.camera % 8] = d; /* (this camera's own: the others keep theirs) */
  car_chase_dist(d);
  options_save();
  cam_toast_text(DIST_TOAST[d]);
}

void app_cinematic_toggle(void) {
  if (!app_racing() || G.local_phase != 0 || bench_on()) return;
  int r = car_cinematic_toggle();
  if (r == 1) cam_toast_text("SHOWCASE");
  else if (r == 0) cam_toast_text("SHOWCASE OFF");
  else cam_toast_text("STOP THE CAR FOR SHOWCASE");
}
#endif

/* the Free Cam (v1.3.2, Full): offered in every single-player race (time attack, story, 10-in-a-row, free drive, Open Roam, the lab), not in a versus or a local match */
static int freecam_available(void) {
#ifdef FURA_LITE
  return 0;
#else
  return !G.vs_race && G.local_phase == 0;
#endif
}
/* the local race's Free Cam (NPC Versus, one human at the full screen: seat 0) */
static int freecam_local_ok(void) {
#ifdef FURA_LITE
  return 0;
#else
  return G.local_phase == 4 && G.local_npc_mode && G.local_full_1p;
#endif
}
/* SPECTATE: a local race of CPUs alone at the full screen, the Free Cam on it for as long as it runs */
static int local_watch(void) {
#ifdef FURA_LITE
  return 0;
#else
  return G.local_full_1p && G.local_cpu[0] && !bench_on();
#endif
}
/* whether seat p's camera is the bumper's (its own car not drawn): not while the Free Cam is on that car, but for the car's own camera */
static int local_view_roof(int p) { return !G.local_car[p].cinematic && !(freecam_active() && p == freecam_car() && !freecam_driven()) && CAM_CYCLE_VIEW[G.local_cam[p] % CAM_CYCLE_COUNT] == CAR_VIEW_ROOF; }
static car_state *replay_saved; /* the race's car state while a replay is shown over it (put back on leaving) */
/* the REPLAY pill: a race of one's own with a recording of at least 2 s (and not the lab: its scaled cars are not recorded) */
static int replay_available(void) {
#ifdef FURA_LITE
  return 0;
#else
  return (freecam_available() || freecam_local_ok()) && !(G.local_phase && G.local_n > 4) && !G.menu.lab_active && replay_length() >= 2.0f; /* (a recording holds three others) */
#endif
}
/* the car state the replay plays into: seat 0's in an NPC Versus (its rival_* fields hold the other seats' cars) */
static car_state *replay_car(void) { return G.local_phase == 4 ? &G.local_car[0] : &G.car; }
static void replay_enter(void) {
#ifndef FURA_LITE
  car_state *rc = replay_car();
  replay_saved = malloc(sizeof *replay_saved);
  if (!replay_saved) return;
  *replay_saved = *rc;
  freecam_begin_replay(rc, replay_length(), G.menu.ctl_touch ? 2 : G.menu.pad_only ? 1 : 0);
  replay_unpack(0.0f, rc);
  cam_toast_text("REPLAY");
#endif
}
static void freecam_enter(void) {
#ifndef FURA_LITE
  /* AUTO needs a stock road, and not a story or 10-in-a-row race: the others' cars would leave it behind */
  freecam_begin(&G.car, !G.fr_custom_map && G.rival < 0 && !G.n_ten, G.menu.ctl_touch ? 2 : G.menu.pad_only ? 1 : 0); /* (the hints of the way it was opened: a tap, a pad-only machine, else the keyboard) */
  G.fc_ai_diff = -1; /* (AUTO: CPU's driver is set up at its level when it first drives) */
  cam_toast_text("FREE CAM");
#endif
}
/* leave it; reopen: the pause menu again (CONTINUE chosen) */
static void freecam_local_enter(void) {
#ifndef FURA_LITE
  freecam_begin(&G.local_car[0], !local_watch(), G.menu.ctl_touch ? 2 : G.menu.pad_only ? 1 : 0);
  freecam_cars(G.local_n, local_watch());
  G.fc_car = 0;
  G.fc_ai_diff = -1;
  if (!local_watch()) cam_toast_text("FREE CAM");
#endif
}
static void freecam_close(car_state *c) {
  if (!freecam_active()) return;
  freecam_end(c);
#ifndef FURA_LITE
  camhit_open(NULL);
#endif
  options_save(); /* (DRONE STICKS, HANDHELD, INVERT STICK, CAR NAME, COLLISION, AUTO FOCUS) */
}
#ifndef FURA_LITE
/* where the road goes from the followed car (freecam_road): a replay's own way, the course's sections, nothing on a DLC map */
static int freecam_road_at(float secs, float units, float p[3], float *yaw) {
  if (freecam_replay_active()) return replay_place(freecam_replay_t() + secs, p, yaw);
  if (G.fr_custom_map) return 0;
  const int local = G.local_phase == 4;
  const float *b = local ? G.local_car[freecam_car()].body : G.car.body;
  float odo, sx, at, ok = 0;
  if (local) car_sim_select(freecam_car());
  if (car_road_own(&odo, &sx) && car_road_place(odo, sx, &p[0], &p[2], &at)) {
    const float back = sinf(at) * b[8] + cosf(at) * b[10] < 0.0f ? -1.0f : 1.0f; /* (Open Roam goes either way) */
    ok = car_road_place(odo + 100.0f * units * back, sx, &p[0], &p[2], yaw), p[1] = NAN;
    if (back < 0.0f) *yaw += 3.14159265f;
  }
  if (local) car_sim_select(0);
  return ok != 0;
}
/* what the cameras keep out of (camhit.h): the map, and the cars as they are drawn, the followed one first */
static void camera_world(const car_state *c) {
  const wpk_scene *map = G.fr_custom_map ? &G.fr_track : &G.track;
  camhit_open(map->path);
  camhit_cars_begin();
  camhit_car(c->body, 9.0f, 13.0f, 23.0f);
  for (int i = 0; i < CAR_OTHERS; ++i)
    if (c->rival_shown[i]) camhit_car(c->rival_body[i], 9.0f, 13.0f, 23.0f);
  for (int i = 0; i < c->n_traffic + c->n_oncomer; ++i) {
    const car_traffic *t = i < c->n_traffic ? &c->traffic[i] : &c->oncomer[i - c->n_traffic];
    const int big = t->model == CAR_TRAFFIC_KZH100G || t->model == CAR_TRAFFIC_TRUCK;
    camhit_car(t->body, big ? 12.5f : 9.0f, big ? 30.0f : 14.0f, big ? 33.0f : 24.0f);
  }
}
static float fc_ear_view[16], fc_ear_pos[3]; /* the last picture's camera, for the sound: between the pictures a step puts the car's own one back */
#endif
static void freecam_picture(car_state *c, float alpha) { /* the camera of this picture, with the cars as they are drawn: alpha of the way to the newest step */
  if (!freecam_active()) return;
#ifndef FURA_LITE
  freecam_road(freecam_road_at);
  camera_world(c);
#endif
  freecam_apply(c, ((double)c->lamp_tick - 1.0 + (double)alpha) / 60.0);
#ifndef FURA_LITE
  memcpy(fc_ear_view, c->cam_view, sizeof fc_ear_view), memcpy(fc_ear_pos, c->cam_pos, sizeof fc_ear_pos);
#endif
}
static void freecam_leave(int reopen) {
  capture_stop();
  if (replay_saved) G.car = *replay_saved, free(replay_saved), replay_saved = NULL;
  freecam_close(&G.car);
  car_autopilot(0);
  if (reopen) {
    G.paused = 1;
    hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h);
    menu_pause_open(&G.menu);
    G.menu.pause.free_cam = 1; /* (CONTINUE chosen, not the pill: OK must go back to the race) */
    G.menu.pause.replay = replay_available();
  }
}
static int road_obs(const car_road_info *road, car_ai_obs *obs) { /* the traffic and the rivals on this car's road (road: its own place) */
  int n_obs = car_read_traffic_road(obs, CAR_AI_MAX_OBS);
  if (road->valid) {
    const float *b = G.car.body;
    for (int k = 0; k < G.n_rival && k < CAR_RIVALS && n_obs < CAR_AI_MAX_OBS; ++k) {
      if (!G.car.rival_shown[k]) continue;
      const float *rb = G.car.rival_body[k];
      float rx = (rb[12] - b[12]) * 0.1f, ry = (rb[13] - b[13]) * 0.1f, rz = (rb[14] - b[14]) * 0.1f;
      float dz = rx * b[8] + ry * b[9] + rz * b[10];
      float dx = -(rx * b[0] + ry * b[1] + rz * b[2]);
      float odo = road->odo + dz * 1000.0f, sx = road->sx + dx * 1000.0f; /* (along this car's nose: right on a straight only) */
      int on_road = 0;
#ifndef FURA_LITE
      on_road = car_road_find(rb[12], rb[14], &odo, &sx);
#endif
      if (on_road || fabsf(dz) < 150.0f) {
        obs[n_obs].odo = odo;
        obs[n_obs].sx = sx;
        obs[n_obs].speed_mps = sqrtf(G.car.rival_effect[k].vel[0] * G.car.rival_effect[k].vel[0] +
                                     G.car.rival_effect[k].vel[2] * G.car.rival_effect[k].vel[2]);
        obs[n_obs].half_w_mm = 940.0f;
        obs[n_obs].len_mm = 4600.0f;
        obs[n_obs].kind = 1;
        obs[n_obs].seat = G.vs_race ? G.rival_pcb[k] : 1 + k; /* (a versus driver's own is its machine's) */
        n_obs++;
      }
    }
  }
  return n_obs;
}
/* one 60 Hz step of an AI driver on this car: its inputs, and the pilot's target, bias and urgency (the versus AI driver's and the Free Cam's CPU) */
static void ai_drive(ai_slot *slot, car_input *out) {
  car_road_info road;
  car_ai_obs obs[CAR_AI_MAX_OBS];
  car_read_road(&road);
  const int n_obs = road_obs(&road, obs);
  ai_step(slot, &G.car, &road, obs, n_obs, out);
}
static void pace_step(void) { /* the Free Cam's camera car, after a step of the car it films */
#ifndef FURA_LITE
  if (!freecam_paced() || G.fr_custom_map) return;
  car_road_info at = { 0 };
  car_ai_obs obs[CAR_AI_MAX_OBS];
  int n = 0;
  if (G.local_phase == 4) {
    const int f = freecam_car();
    for (int q = 0; q < G.local_n; ++q) {
      if (q == f) continue;
      car_sim_select(q);
      if (car_road_own(&at.odo, &at.sx)) obs[n++] = (car_ai_obs){ at.odo, at.sx, hypotf(G.local_car[q].speed, G.local_car[q].phys.lat), 940.0f, 4600.0f, 1, q };
    }
    car_sim_select(f);
    n += car_read_traffic_road(obs + n, CAR_AI_MAX_OBS - n);
  } else {
    at.valid = car_road_own(&at.odo, &at.sx);
    n = road_obs(&at, obs);
  }
  for (int i = 0; i < n; ++i) obs[i].kind = 0, obs[i].seat = -1; /* (it gives way to a racer as to any car) */
  freecam_tick(G.local_phase == 4 ? &G.local_car[freecam_car()] : &G.car, obs, n);
#endif
}

#ifndef FURA_LITE
/* SHOWCASE over the scene just drawn (w x h pixels): its bars, the car's name and power, black between two shots */
static void showcase_draw(const car_state *c, const menu_state *m, int w, int h) {
  float black, bars, name;
  if (!freecam_showcase(&black, &bars, &name)) {
    if (freecam_active()) return;
    bars = c->cine_bar;
    const int on = bars > 0.0f && (c->cinematic || c->cine_t < 0.0f); /* (off already: the bars go out, nothing else) */
    black = on ? sc_black(c->cine_t) : 0.0f, name = on && showcase_name ? sc_name(c->cine_t) : 0.0f;
  }
  if (bars <= 0.0f && black <= 0.0f) return;
  const float W = (float)w, H = (float)h, bar = floorf(SC_BARS * H * bars + 0.5f), k = fminf(H / 768.0f, W / 900.0f);
  hud_ui_begin_px(W, H);
  if (name > 0.0f) {
    char s[96], hp[16];
    menu_car_name(m->maker, m->car, m->color, s, sizeof s);
    snprintf(hp, sizeof hp, "%d HP", hud_tune_hp());
    const float x = 40.0f * k, y = H - bar - 98.0f * k, px = fminf(4.0f * k, (W - x - 62.0f * k) / fmaxf(hud_ui_text_width(s, 1.0f), 1.0f));
    hud_ui_rect(x, y, 4.0f * k, 66.0f * k, 1.0f, 0.55f, 0.15f, name);
    for (int i = 0; i < 2; ++i) { /* (a shadow, or a white road takes it) */
      const float d = i ? 0.0f : 2.0f * k, v = (float)i;
      hud_ui_text(s, x + 18.0f * k + d, y + 2.0f * k + d, px, v, v, v, name * (i ? 1.0f : 0.6f));
      hud_ui_text(hp, x + 18.0f * k + d, y + 40.0f * k + d, 2.8f * k, 0.85f * v, 0.85f * v, 0.85f * v, name * (i ? 1.0f : 0.6f));
    }
  }
  if (bar > 0.0f) hud_ui_rect(0, 0, W, bar, 0, 0, 0, 1), hud_ui_rect(0, H - bar, W, bar, 0, 0, 0, 1);
  if (black > 0.0f) hud_ui_rect(0, 0, W, H, 0, 0, 0, black);
  hud_ui_end();
}
/* the map round the cars SHOWCASE is on, once a frame: no wall in its shots */
static void showcase_world(void) {
  static int on;
  float at[12];
  int n = 0;
  if (freecam_active()) { on = 0; return; } /* (it has the map itself) */
  const int cars = G.local_phase == 4 ? G.local_n : 1;
  for (int p = 0; p < cars && n < 4; ++p) {
    const car_state *c = G.local_phase == 4 ? &G.local_car[p] : &G.car;
    if (c->cine_soon) memcpy(at + 3 * n++, c->body + 12, 3 * sizeof *at);
  }
  if (!n && !on) return;
  on = n > 0;
  camhit_open(on ? (G.fr_custom_map ? &G.fr_track : &G.track)->path : NULL);
  if (on) camhit_cars_begin(), camhit_near(at, n, 200.0f), car_showcase_way(camhit_view, camhit_ready);
}
#endif

/* the Free Cam's photo and video buttons: the scene is drawn, its controls are not yet (the frame is taken clean) */
static void freecam_capture(float dt) {
#ifndef FURA_LITE
  int req = freecam_take_capture();
  { /* test: MT3DX_FREECAM_PHOTO=<n> a photo n frames after the Free Cam opened, MT3DX_FREECAM_REC=<a>:<b> the recording started at frame a and stopped at b */
    static int calls = -1, pa, ra, rb;
    if (calls < 0) {
      calls = 0;
      pa = getenv("MT3DX_FREECAM_PHOTO") ? atoi(getenv("MT3DX_FREECAM_PHOTO")) : 0;
      if (getenv("MT3DX_FREECAM_REC")) sscanf(getenv("MT3DX_FREECAM_REC"), "%d:%d", &ra, &rb);
    }
    ++calls;
    if (calls == pa) req |= 1;
    if (calls == ra || calls == rb) req |= 2;
  }
  const char *msg = capture_service(G.save_dir, G.fb_w, G.fb_h, dt, req & 1, (req >> 1) & 1);
  if (msg) cam_toast_text(msg);
  if (req & 1) freecam_flash();
  float secs;
  const int rec = capture_recording(&secs);
  freecam_capture_state(rec, secs);
#else
  (void)dt;
#endif
}

int app_freecam_active(void) { return freecam_input(); }
void app_freecam_key(int k, int down) { freecam_key(k, down); }
void app_freecam_mouse(float dx, float dy, float wheel) { freecam_mouse(dx, dy, wheel); }

#ifndef FURA_LITE
/* ---- DLC course times (v1.3.3): <save>/dlc_times.txt, a line "id total_ms best_lap_ms" per pack ---- */
#define DT_MAX 64
typedef struct { char id[64]; int total, lap; } dlc_time;
static int dlc_times_load(dlc_time *t) {
  char path[1200], line[256];
  int n = 0;
  snprintf(path, sizeof path, "%s/dlc_times.txt", G.save_dir);
  FILE *f = fopen(path, "r");
  while (f && n < DT_MAX && fgets(line, sizeof line, f))
    if (sscanf(line, "%63s %d %d", t[n].id, &t[n].total, &t[n].lap) == 3) n++;
  if (f) fclose(f);
  return n;
}
/* a file written whole to tmp takes the old one's place; a failed write (a full disk) leaves the old one */
static void dlc_file_done(FILE *f, const char *tmp, const char *path) {
  int bad = ferror(f);
  bad |= fclose(f) != 0;
  if (bad) {
    remove(tmp);
    return;
  }
#ifdef _WIN32
  remove(path); /* (rename does not replace a file there) */
#endif
  rename(tmp, path);
}
/* the line's name: a time with a modded car's own gears is another one */
static const char *dlc_time_id(const char *id, int own) {
  static char s[64];
  snprintf(s, sizeof s, own ? "own#%.59s" : "%.63s", id);
  return s;
}
int app_dlc_best_ms(const char *id, int own, int *lap_ms) {
  id = dlc_time_id(id, own);
  dlc_time t[DT_MAX];
  int n = dlc_times_load(t);
  for (int i = 0; i < n; ++i)
    if (!strcmp(t[i].id, id)) { if (lap_ms) *lap_ms = t[i].lap; return t[i].total; }
  if (lap_ms) *lap_ms = 0;
  return 0;
}
/* a finished run (or a lap of one that is not: total_ms 0): keeps the better total and lap; returns 1 if the total is a new record */
static int dlc_time_put(const char *id, int own, int total_ms, int lap_ms) {
  id = dlc_time_id(id, own);
  dlc_time t[DT_MAX];
  int n = dlc_times_load(t), k = 0, rec = 1;
  while (k < n && strcmp(t[k].id, id)) k++;
  if (k == n) {
    if (n >= DT_MAX) return 0;
    snprintf(t[n].id, sizeof t[n].id, "%s", id);
    t[n].total = t[n].lap = 0;
    n++;
  }
  if (total_ms <= 0 || (t[k].total > 0 && total_ms >= t[k].total)) rec = 0;
  if (rec) t[k].total = total_ms;
  if (lap_ms > 0 && (t[k].lap <= 0 || lap_ms < t[k].lap)) t[k].lap = lap_ms;
  char path[1200], tmp[1210];
  snprintf(path, sizeof path, "%s/dlc_times.txt", G.save_dir);
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *f = fopen(tmp, "w");
  if (!f) return rec;
  for (int i = 0; i < n; ++i) fprintf(f, "%s %d %d\n", t[i].id, t[i].total, t[i].lap);
  dlc_file_done(f, tmp, path);
  return rec;
}

/* ---- the best lap at each gate: <save>/dlc_splits.txt, a line "id best_lap_ms gates ms ms ..." per pack (a file of its own: a version
 * from before it reads a longer line in dlc_times.txt as two). Only used with the lap and the number of gates it was made with ---- */
static int dlc_splits_load(const char *id, int lap_ms, int gates, float *s) {
  char path[1200], line[512], key[80];
  int ok = 0;
  snprintf(path, sizeof path, "%s/dlc_splits.txt", G.save_dir);
  const int kl = snprintf(key, sizeof key, "%s %d %d ", id, lap_ms, gates);
  FILE *f = fopen(path, "r");
  while (f && !ok && fgets(line, sizeof line, f)) {
    if (strncmp(line, key, (size_t)kl)) continue;
    char *c = line + kl, *e;
    int i = 0;
    for (; i < gates; ++i, c = e) {
      const long ms = strtol(c, &e, 10);
      if (e == c || ms < 0) break;
      s[i] = (float)ms * 0.001f;
    }
    ok = i == gates;
  }
  if (f) fclose(f);
  return ok;
}
static void dlc_splits_put(const char *id, int lap_ms, int gates, const float *s) {
  char path[1200], tmp[1210], line[512];
  snprintf(path, sizeof path, "%s/dlc_splits.txt", G.save_dir);
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *o = fopen(tmp, "w"), *f = o ? fopen(path, "r") : NULL;
  if (!o) return;
  const size_t il = strlen(id);
  while (f && fgets(line, sizeof line, f))
    if (strncmp(line, id, il) || line[il] != ' ') fputs(line, o);
  if (f) fclose(f);
  fprintf(o, "%s %d %d", id, lap_ms, gates);
  for (int i = 0; i < gates; ++i) fprintf(o, " %d", (int)(s[i] * 1000.0f + 0.5f));
  fputc('\n', o);
  dlc_file_done(o, tmp, path);
}

/* ---- Tier B track: the gates' timer, its HUD, the finish ---- */
static void track_fmt(char *out, size_t n, float s) {
  int ms = (int)(s * 1000.0f + 0.5f);
  snprintf(out, n, "%d'%02d\"%03d", ms / 60000, ms / 1000 % 60, ms % 1000);
}
static void track_run_begin(const dlc_pack *pk) { /* the timer from the start line, the stored bests behind it */
  int lap_ms = 0, best_ms = app_dlc_best_ms(pk->id, G.car.own_gears != 0, &lap_ms);
  if (pk != &G.track_pk) G.track_pk = *pk;
  snprintf(G.dlc_course_id, sizeof G.dlc_course_id, "%s", pk->id);
  snprintf(G.dlc_course_name, sizeof G.dlc_course_name, "%s", pk->name);
  hud_set_records((float)best_ms * 0.001f, (float)best_ms * 0.001f);
  track_begin(G.track_pk.gates, pk->n_gates, pk->track_laps, (float)best_ms * 0.001f, (float)lap_ms * 0.001f);
  float s[DLC_MAX_GATES];
  if (pk->track_laps > 0 && lap_ms > 0 && dlc_splits_load(dlc_time_id(pk->id, G.car.own_gears != 0), lap_ms, pk->n_gates, s)) track_set_best_splits(s);
  G.top_kmh = 0;
  G.track_on = 1, G.track_t = 0.0f, G.track_prev_ok = 0, G.track_finish_shown = 0;
}
static void track_frame(void) {
  if (!G.track_on || G.in_menu || G.paused) return;
  const track_info *ti = track_get();
  if (!ti) return;
  { /* the arcade's time attack boxes, with the lap (or gate) in place of the distance and a row per lap in place of the sections */
    int cur = ti->laps > 0 ? (ti->lap > ti->laps ? ti->laps : ti->lap) : (ti->next > ti->n_gates - 1 ? ti->n_gates - 1 : ti->next);
    hud_set_track(1, ti->laps == 0, cur, ti->laps > 0 ? ti->laps : ti->n_gates - 1, ti->started ? ti->total_s : 0.0f, ti->sec_t, ti->n_done, ti->started ? ti->cur_s : 0.0f);
  }
  if (ti->finished) { /* the line is crossed: the race ends as a goal does (the FINISH, the page, the menus), the arcade's own clock being off */
    G.car.race.state = CAR_RACE_GOAL, G.car.race.over = 1, G.car.race.total = ti->total_s;
    return;
  }
  float pos[3] = { G.car.pos[0] * 0.1f, G.car.pos[1] * 0.1f, G.car.pos[2] * 0.1f };
  if (G.car.race.state != CAR_RACE_RUN) { G.track_prev_ok = 0; return; }
  if (!G.track_prev_ok) memcpy(G.track_prev, pos, sizeof pos);
  G.track_prev_ok = 1;
  G.track_t += 1.0f / 60.0f;
  int ev = track_step(G.track_prev, pos, G.track_t);
  memcpy(G.track_prev, pos, sizeof pos);
  if (!ev) return;
  char a[24], msg[64];
  const int own = G.car.own_gears != 0;
  if (ev & TRACK_EV_LAP && ti->last_lap_s == ti->best_lap_s) { /* (kept now: the run may be left before its end) */
    const int lap_ms = (int)(ti->best_lap_s * 1000.0f + 0.5f);
    dlc_time_put(G.dlc_course_id, own, 0, lap_ms);
    if (track_best_splits()) dlc_splits_put(dlc_time_id(G.dlc_course_id, own), lap_ms, ti->n_gates, track_best_splits());
  }
  if (ev & TRACK_EV_FINISH) {
    int rec = dlc_time_put(G.dlc_course_id, own, (int)(ti->total_s * 1000.0f + 0.5f), (int)(ti->best_lap_s * 1000.0f + 0.5f));
    G.track_finish_shown = 1 + rec;
    fprintf(stderr, "track: finish %s total %.3f best lap %.3f%s\n", G.dlc_course_id, (double)ti->total_s, (double)ti->best_lap_s, rec ? " (record)" : "");
    G.car.race.state = CAR_RACE_GOAL, G.car.race.over = 1, G.car.race.total = ti->total_s;
    return;
  } else if (ev & TRACK_EV_LAP) {
    track_fmt(a, sizeof a, ti->last_lap_s);
    snprintf(msg, sizeof msg, "LAP %d  %s", ti->lap, a);
    fprintf(stderr, "track: lap %d %.3f\n", ti->lap, (double)ti->last_lap_s);
  } else if (ti->has_delta && ti->last_gate > 0) {
    snprintf(msg, sizeof msg, "%s%.2f", ti->split_delta_s < 0.0f ? "-" : "+", (double)fabsf(ti->split_delta_s));
    fprintf(stderr, "track: gate %d delta %.3f\n", ti->last_gate, (double)ti->split_delta_s);
  } else {
    fprintf(stderr, "track: gate %d at (%.1f, %.1f, %.1f) m, t %.2f\n", ti->last_gate, (double)pos[0], (double)pos[1], (double)pos[2], (double)G.track_t);
    return;
  }
  cam_toast_text(msg);
}
/* the result page's data for a finished track: the stock page, a lap (or gate stretch) per section row, the pack's name and bests */
static void track_result(menu_result *res) {
  const track_info *ti = track_get();
  if (!ti) return;
  memset(res, 0, sizeof *res);
  snprintf(res->name, sizeof res->name, "%s", G.dlc_course_name);
  for (int i = 0; i < ti->n_done && i < MENU_SECTIONS; ++i) res->section[i] = ti->sec_t[i] + 0.0005f; /* (the page cuts to ms: rounded here, as dlc_times.txt keeps them) */
  res->total = ti->total_s + 0.0005f;
  int b = app_dlc_best_ms(G.dlc_course_id, G.car.own_gears != 0, NULL); /* (stored at the finish) */
  res->course_record = res->car_record = res->personal = b > 0 ? (float)b * 0.001f + 0.0005f : ti->total_s + 0.0005f;
  res->new_course = res->new_car = res->new_personal = G.track_finish_shown == 2;
  res->top_speed = (int)G.top_kmh;
}
#else
static void track_run_begin(const dlc_pack *pk) { (void)pk; }
static void track_frame(void) {}
static void track_result(menu_result *res) { (void)res; }
#endif

static int restart_now; /* this menu frame is the pause menu's RESTART starting the race again */

static int pack_sky_city = -2; /* a DLC map's own sky is up in place of this city's (-2: it is not) */

static void freeroam_cleanup(void) {
  if (pack_sky_city != -2) { /* the city's skies again, for the next map without a sky of its own */
    G.extras_city = -1;
    extras_open(pack_sky_city < 0 ? 0 : pack_sky_city);
    pack_sky_city = -2;
  }
  track_end();
  hud_set_track(0, 0, 0, 0, 0.0f, NULL, 0, 0.0f);
  hud_set_ta_name(NULL);
  G.track_on = G.dlc_tier_a = G.track_finish_shown = 0;
  G.dlc_course_id[0] = 0;
  car_custom_map_detach();
  wpk_free(&G.fr_track); /* (one half loaded too; nothing in it: nothing to free) */
  memset(&G.fr_track, 0, sizeof G.fr_track);
  col_free(&G.fr_col);
#ifndef FURA_LITE
  if (G.fr_load) menu_map_page(&G.menu, NULL, 0);
#endif
  G.fr_load = 0;
  G.fr_active = 0;
  G.fr_custom_map = 0;
  G.fr_pack_id[0] = 0;
  car_set_freeroam_unchained(0);
  hud_set_hide_minimap(0);
  hud_set_custom_map(NULL, NULL, NULL, 0);
}

void app_freeroam_reset(void) {
  if (!G.in_menu && G.fr_active && G.fr_custom_map) {
    car_custom_map_reset();
    cam_toast_text("RESET TO ROAD");
    fprintf(stderr, "freeroam: reset to road\n");
  }
}

void app_freeroam_log_coord(void) {
  if (G.in_menu) return;
  float xm = G.car.pos[0] * 0.1f, ym = G.car.pos[1] * 0.1f, zm = G.car.pos[2] * 0.1f;
  float yaw_deg = G.car.yaw * (180.0f / 3.14159265f);
  fprintf(stderr, "[F9 SPAWN] { \"name\": \"Point\", \"pos\": [%.2f, %.2f, %.2f], \"yaw\": %.1f }\n", xm, ym, zm, yaw_deg);
  char path[1200];
  snprintf(path, sizeof path, "%s/f9_spawns.txt", G.save_dir);
  FILE *f = fopen(path, "a");
  if (f) {
    fprintf(f, "{ \"name\": \"Point\", \"pos\": [%.2f, %.2f, %.2f], \"yaw\": %.1f },\n", xm, ym, zm, yaw_deg);
    fclose(f);
  }
  cam_toast_text("F9 COORD LOGGED");
}

static int vs_addr_char_ok(int ch) {
  return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
         ch == '.' || ch == '-' || ch == ':';
}

void app_vs_kbd_row(int on) { G.menu.vs_kbd_row = on != 0; }

int app_vs_kbd_req(char *initial, int cap) {
  if (!G.menu.vs_kbd_req) return 0;
  G.menu.vs_kbd_req = 0;
  if (initial && cap > 0) snprintf(initial, (size_t)cap, "%s", G.menu.vs.ip);
  return 1;
}

void app_vs_set_addr(const char *addr) {
  if (!addr) return;
  size_t k = 0;
  for (size_t i = 0; addr[i] && k < sizeof G.menu.vs.ip - 1; ++i) {
    unsigned char c = (unsigned char)addr[i];
    if (vs_addr_char_ok(c)) G.menu.vs.ip[k++] = (char)c;
  }
  G.menu.vs.ip[k] = 0;
  G.menu.vs.caret = (int)k, G.menu.vs.sel_a = -1;
}

void app_pad_kind(int kind) { freecam_pad(kind); }

/* A pad that goes (its battery, its cable) pauses the race it was driving: a race of one's own if a pad was the last thing used, a local race that
 * somebody plays. Not a versus, which has no pause. Looked at in app_frame, after the platform has let go of what the pad held. */
static void pad_gone_pause(void) {
  if (!pad_gone) return;
  const int by = pad_gone;
  pad_gone = 0;
  if (G.local_phase == 4) {
    if (!G.local_paused && !local_watch()) local_pause_open(by);
  } else if (pad_played && !G.vs_race && app_racing())
    G.hud.pause_pressed++;
}
void app_set_pad_info(int slot, const char *name) {
  if (slot < 0 || slot >= 4) return;
  if (!(name && *name) && G.menu.local_pad_names[slot][0]) pad_gone = slot + 1;
  if (name && *name) snprintf(G.menu.local_pad_names[slot], sizeof G.menu.local_pad_names[slot], "%s", name);
  else G.menu.local_pad_names[slot][0] = 0;
}

/* the wheel's forces now (ffb.c): the race's, or the test's anywhere; nothing outside a running race (the pause, the menus, the countdown) */
void app_ffb(ffb_out *o) {
  if (!(G.car.race.play_state == 2 && G.car.race.countdown <= 0.0f && app_racing() && !G.paused)) ffb_step(&G.car, 0);
  ffb_get(o);
}

/* the race's action of each bindable one (bind.h BR_*) */
static const signed char RACE_KEY[BR_COUNT] = { APP_KEY_LEFT, APP_KEY_RIGHT, APP_KEY_ACCEL, APP_KEY_BRAKE, APP_KEY_SHIFT_UP,
                                                APP_KEY_SHIFT_DOWN, APP_KEY_CAMERA, APP_KEY_TRANS, APP_KEY_PAUSE,
                                                APP_KEY_GEAR_1, APP_KEY_GEAR_2, APP_KEY_GEAR_3, APP_KEY_GEAR_4, APP_KEY_GEAR_5, APP_KEY_GEAR_6, APP_KEY_FLASH,
                                                -1 /* (QUIT GAME: app_input's own) */ };

int app_bind_capturing(void) { return menu_bind_capturing(&G.menu); }

_Static_assert(AXIS_COUNT <= 56, "hud.ax_raw and menu.axis_raw hold 56 axes");

void app_axis(int axis, float v) {
  if (axis < 0 || axis >= AXIS_COUNT) return;
  if (v <= AXIS_GONE) { /* (no device sends it now: bind.h) */
    bind_axis_live(axis, 0);
    G.hud.ax_raw[axis] = G.menu.axis_raw[axis] = 0.0f;
    return;
  }
  bind_axis_live(axis, 1);
  if (fabsf(v) > 0.5f) pad_played = axis < AXIS_W0; /* (a wheel is no pad) */
  G.hud.ax_raw[axis] = G.menu.axis_raw[axis] = v;
  menu_axis_capture(&G.menu, axis, v);
}

void app_axis_p(int player, int axis, float v) {
  if (axis < 0 || axis >= AXIS_COUNT) return;
  if (G.local_phase == 0) {
    if (player == 0) app_axis(axis, v);
    return;
  }
  if (player >= 0 && player < G.local_n) G.local_hud[player].ax_raw[axis] = v;
  if (fabsf(v) > 0.5f) local_pad_used(player);
  if (player == 0) G.menu.axis_raw[axis] = v;
}

void app_readout(int on) {
  G.menu.readout_on = on < 0 ? !G.menu.readout_on : on != 0;
  G.menu.garage_changed = 1; /* (the options are saved) */
}

/* MT3DX_PHYS in the environment shows the panel without the option (the test runs' shots) */
static int phys_env(void) {
  static int on = -1;
  if (on < 0) on = getenv("MT3DX_PHYS") != NULL;
  return on;
}

void app_tune(int on) { /* the steering filter's tuning panel (F5) */
  G.hud.tune_open = on < 0 ? !G.hud.tune_open : on != 0;
}

void app_phys(int on) {
  G.menu.phys_on = on < 0 ? !G.menu.phys_on : on != 0;
  G.menu.garage_changed = 1;
}

/* what the held race keys really are (kept through the pause, which lets go of the pedals: after it they are held again, not only the ones pressed since) */
static unsigned kb_phys;
static void kb_track(int key, int down) {
  static const unsigned HELD_BITS[] = { HUD_KB_LEFT, HUD_KB_RIGHT, HUD_KB_ACCEL, HUD_KB_BRAKE };
  if (key < APP_KEY_LEFT || key > APP_KEY_BRAKE) return;
  if (down) kb_phys |= HELD_BITS[key];
  else kb_phys &= ~HELD_BITS[key];
}

void app_input_p(int player, int kind, int code, int down, int repeat) {
  if (tr_input(kind, code, down)) return;
  if (G.local_phase == 0) {
    if (player == 0) app_input(kind, code, down, repeat);
    return;
  }
  int all_cpu = 1;
  for (int i = 0; i < G.local_n; ++i) all_cpu &= G.local_cpu[i] != 0;
  if (kind == BIND_PAD && down) local_pad_used(player);
  int race = bind_lookup(BIND_RACE, kind, code);
  int menu = bind_lookup(BIND_MENU, kind, code);
  int is_pause = (race >= 0 && RACE_KEY[race] == APP_KEY_PAUSE) || (kind == BIND_PAD && code == BP_START);
#ifndef FURA_LITE
  if (down && local_result_page()) { /* (OK or START, anyone's: on to Continue?) */
    if (!repeat && (menu == MENU_ACT_OK || is_pause)) G.local_load_skip = 1;
    return;
  }
#endif
  if (freecam_input()) { /* the local race's Free Cam takes seat 0's pad (the keyboard comes as app_freecam_key); a key let go still reaches the held keys */
    if (player == 0 && kind == BIND_PAD) freecam_button(code, down);
    if (!down && race >= 0 && player >= 0 && player < 4) {
      static const unsigned HELD_FC[] = { HUD_KB_LEFT, HUD_KB_RIGHT, HUD_KB_ACCEL, HUD_KB_BRAKE };
      const int k = RACE_KEY[race];
      if (k >= APP_KEY_LEFT && k <= APP_KEY_BRAKE) G.local_kb[player] &= ~HELD_FC[k];
    }
    return;
  }
  if (down && (menu == MENU_ACT_BACK || is_pause) && bench_stop()) return;
  /* Pause (keyboard P or any controller START/+) is ALWAYS available during a race, including Full-CPU and PAD_ONLY */
  if (G.local_phase == 4 && is_pause && down && !repeat) {
    int by = (player >= 0 && player < 4) ? player + 1 : 1;
    if (!G.local_paused) {
      G.local_paused = 1;
      G.local_pause_by = by;
      menu_pause_open_local(&G.menu, 0, G.local_pause_by);
      snd_quiet();
    } else if (!G.menu.pause.deciding) {
      menu_action(&G.menu, MENU_ACT_BACK);
    }
    return;
  }
  if (G.local_phase == 4 && G.local_paused) {
    if (down && menu >= 0 && (!repeat || menu <= BM_DOWN)) menu_action(&G.menu, menu);
    return;
  }
  if (G.local_phase == 5) {
    if (down && menu >= 0 && (!repeat || menu <= BM_DOWN)) menu_action(&G.menu, menu);
    return;
  }
  if (G.local_phase == 6) { /* (OK or START, anyone's: the next cars) */
    if (down && !repeat && (menu == MENU_ACT_OK || is_pause)) G.local_load_skip = 1;
    return;
  }
  if (player < 0 || player >= G.local_n) return;
  if (player == 0 && kind == BIND_KEY && app_p1_input_mode() == APP_P1_PAD_ONLY && !all_cpu) return;
  /* Always track physical held pedals/steering so key releases during pause or menu transitions never stick */
  if (race >= 0 && !repeat) {
    static const unsigned HELD[] = { HUD_KB_LEFT, HUD_KB_RIGHT, HUD_KB_ACCEL, HUD_KB_BRAKE };
    int k = RACE_KEY[race];
    if (k >= APP_KEY_LEFT && k <= APP_KEY_BRAKE) {
      if (down) G.local_kb[player] |= HELD[k];
      else G.local_kb[player] &= ~HELD[k];
    }
  }
  if (G.local_phase == 4) {
    if (race >= 0 && down && !repeat) {
      int k = RACE_KEY[race];
      switch (k) {
      case APP_KEY_SHIFT_UP: G.local_hud[player].shift_up++; break;
      case APP_KEY_SHIFT_DOWN: G.local_hud[player].shift_down++; break;
      case APP_KEY_CAMERA: G.local_hud[player].camera_pressed++; break;
      case APP_KEY_TRANS: G.local_hud[player].trans_pressed++; break;
      case APP_KEY_GEAR_1: case APP_KEY_GEAR_2: case APP_KEY_GEAR_3: case APP_KEY_GEAR_4: case APP_KEY_GEAR_5: case APP_KEY_GEAR_6:
        G.local_hud[player].gear_set = k - APP_KEY_GEAR_1 + 1;
        break;
      }
    }
    return;
  }
  /* Phases 1..3: simultaneous split-viewport menus (or full-screen 1P menus in NPC Versus) */
  if (down && menu >= 0 && (!repeat || menu <= BM_DOWN)) {
    /* In All-CPU Tuning showcase, pressing OK skips straight to the race */
    if (G.local_phase == 3 && all_cpu && menu == MENU_ACT_OK) {
      G.local_cpu_tune_t = 1;
      return;
    }
    const int seat = player == 0 ? local_pick_seat() : player;
    if (!G.local_cpu[seat] || (player == 0 && G.local_phase < 3)) menu_action(&G.local_menu[seat], menu);
  }
}

void app_input(int kind, int code, int down, int repeat) {
  if (tr_input(kind, code, down)) return;
  if (down) pad_played = kind == BIND_PAD;
  if (down && menu_bind_wants(&G.menu, kind, code)) { /* the binding screen waits for an input (or Delete): it takes this one */
    menu_bind_capture(&G.menu, kind, code);
    return;
  }
  if (freecam_active()) { /* the Free Cam takes the pad (the keyboard comes as app_freecam_key); a key let go still reaches the race's */
    if (kind == BIND_PAD) freecam_button(code, down);
    if (!down) {
      int r = bind_lookup(BIND_RACE, kind, code);
      if (r >= 0) kb_track(RACE_KEY[r], 0), app_key(RACE_KEY[r], 0);
    }
    return;
  }
  if (kind == BIND_KEY && (code == 0x400000E0 || code == 0x400000E4)) menu_vs_ctrl(&G.menu, down); /* (SDLK_LCTRL, SDLK_RCTRL) */
  if (down && G.in_menu && !G.paused && menu_mods_type(&G.menu, kind, code)) return; /* (MODS' text field) */
  if (kind == BIND_KEY && down && !app_racing() && menu_vs_type(&G.menu, code)) return; /* (the online join screen's field: typed on a keyboard too) */
  int race = bind_lookup(BIND_RACE, kind, code);
  if (race == BR_QUIT) { /* QUIT GAME, anywhere: twice in two seconds (the first press says so) */
    if (down && !repeat) {
      const bind_slot s = { kind, code };
      if (app_quit_request(bind_name(&s))) G.quit_now = 1;
    }
    return;
  }
  if (race >= 0 && !repeat) kb_track(RACE_KEY[race], down);
  if (app_racing()) {
    if (race >= 0 && !repeat) app_key(RACE_KEY[race], down); /* (app_key lets go always, presses only in a race) */
#ifndef FURA_LITE
    else if (down && !repeat && kind == BIND_PAD && code == BP_BACK) app_cinematic_toggle(); /* SELECT / Switch - : stationary cinematic cam */
#endif
    return;
  }
  if (race >= 0 && !down) app_key(RACE_KEY[race], 0); /* a key let go after the race has ended */
  if (race >= 0 && down && !repeat && RACE_KEY[race] == APP_KEY_FLASH) G.menu.act_interrupt = 1; /* (the interrupt switch's job in the menus: menu.c) */
  int menu = bind_lookup(BIND_MENU, kind, code);
  if (G.in_menu && !G.paused && menu_viewer_key(&G.menu, kind, code, menu, down, repeat)) return; /* (EXTRAS' car viewer: its held keys, and its own) */
  G.menu.act_rep = repeat;
  if (down && menu >= 0 && (!repeat || menu <= BM_DOWN)) app_menu_action(menu); /* (BM_* are MENU_ACT_*'s order) */
  /* Esc, while it pauses the race (its default) and the menus give it nothing: the menus' BACK (not on the starting page, where BACK would do nothing) */
  if (down && !repeat && menu < 0 && race == BR_PAUSE && kind == BIND_KEY && code == 27 && G.in_menu && G.menu.screen > MENU_START) app_menu_action(BM_BACK);
}

void app_key(int key, int down) {
  static const unsigned HELD[] = { HUD_KB_LEFT, HUD_KB_RIGHT, HUD_KB_ACCEL, HUD_KB_BRAKE };
  kb_track(key, down);
  if (key >= APP_KEY_LEFT && key <= APP_KEY_BRAKE) {
    if (down && !app_racing()) return;
    if (down) G.hud.kb |= HELD[key];
    else G.hud.kb &= ~HELD[key];
    return;
  }
  if (key == APP_KEY_FLASH) { /* (held: the headlights flash while it is, from the press) */
    /* a press starts three blinks; holding does not repeat them, and a press while they run does nothing: the next three need a press of their own */
    if (down && app_racing() && !G.flash_on) G.flash_on = 1, G.flash_t0 = G.car.lamp_tick;
    return;
  }
  if (key == APP_KEY_PAUSE && down && G.local_phase == 4) {
    if (!G.local_paused) {
      G.local_paused = 1;
      G.local_pause_by = 1;
      menu_pause_open_local(&G.menu, 0, 1);
      snd_quiet();
    } else if (!G.menu.pause.deciding) {
      menu_action(&G.menu, MENU_ACT_BACK);
    }
    return;
  }
  if (!down || !app_racing()) return;
  switch (key) {
  case APP_KEY_SHIFT_UP: G.hud.shift_up++; break;
  case APP_KEY_SHIFT_DOWN: G.hud.shift_down++; break;
  case APP_KEY_CAMERA: G.hud.camera_pressed++; break;
  case APP_KEY_TRANS: G.hud.trans_pressed++; break;
  case APP_KEY_PAUSE: G.hud.pause_pressed++; break;
  case APP_KEY_GEAR_1: case APP_KEY_GEAR_2: case APP_KEY_GEAR_3: case APP_KEY_GEAR_4: case APP_KEY_GEAR_5: case APP_KEY_GEAR_6:
    G.hud.gear_set = key - APP_KEY_GEAR_1 + 1; /* (the H shifter: the lever goes to that gear at once) */
    break;
  }
}

void app_tilt(float radians) { G.tilt = radians; }
int app_wants_tilt(void) { return G.menu.gyro == HUD_STEER_GYRO; }

/* the OPTION screen's steering for the race's keys: the tilt for a full lock, 50 degrees at
 * sensitivity 1 down to 15 at 10 */
static void hud_options(int split) { /* split: a view for each player, where the places chosen for a full screen do not fit: the default layout */
  /* (menu.gyro holds the steering: keys, tilt, wheel or stick) */
  if (G.hud.steer_mode != G.menu.gyro) G.hud.steer_touch = 0, G.hud.steer_v = G.hud.wheel_turn = 0;
  G.hud.steer_mode = G.menu.gyro;
  G.hud.gyro = G.menu.gyro == HUD_STEER_GYRO;
  G.hud.slide = G.menu.pedal_slide;
  G.hud.center_tach = G.menu.center_tach;
  G.hud.tilt = G.tilt;
  G.hud.key_alpha = 0.1f * (float)(G.menu.key_alpha < 1 ? 1 : G.menu.key_alpha > 10 ? 10 : G.menu.key_alpha);
  G.hud.full = (50.0f - (float)(G.menu.gyro_sens - 1) * (35.0f / 9.0f)) * 0.0174533f;
  /* the KEY LAYOUT's (menu.c MENU_LAYOUT) */
  for (int g = 0; g < HUD_KEY_GROUPS; ++g)
    if (split) hud_layout_set(g, 1, 0, 0);
    else hud_layout_set(g, (float)G.menu.key_k[g] * 0.01f, (float)G.menu.key_dx[g], (float)G.menu.key_dy[g]);
  for (int e = 0; e < HUD_ELEMENTS; ++e)
    if (split) hud_el_set(e, 1, 0, 0);
    else hud_el_set(e, (float)G.menu.el_k[e] * 0.01f, (float)G.menu.el_dx[e], (float)G.menu.el_dy[e]);
}

int app_screen(void) { return G.in_menu ? (int)G.menu.screen : -1; }

int app_exit_requested(void) { return menu_exit_requested(&G.menu) || bench_quit() || G.sd_exit || G.quit_now; } /* (quit_now: QUIT GAME pressed twice) */
int app_exit_for_import(void) { return G.sd_exit; }

void app_press_start(void) {
  if (G.in_menu) menu_start(&G.menu);
}

int app_movie(void) { return G.in_menu ? menu_movie(&G.menu) : -1; }

void app_movie_done(void) {
  if (G.in_menu) menu_movie_done(&G.menu);
}

/* the race's song stops with the last 10-in-a-row rival (clAudio::stopStream); result2 still
 * plays the result's (0x6d) */
/* the overall level, 0..1: silent in a test run (a menu script, shots or an auto quit) unless MT3DX_AUDIO is set (not 0), and with MT3DX_AUDIO=0; the saved level is untouched */
static float master_level(void) {
  static int quiet = -1;
  if (quiet < 0) { /* (MT3DX_AUDIO=0 silent always, another value heard; it was any value heard, 0 too) */
    const char *a = getenv("MT3DX_AUDIO");
    quiet = a ? atoi(a) == 0 : getenv("MT3DX_SCRIPT") || getenv("MT3DX_SHOT") || getenv("MT3DX_AUTOQUIT");
  }
  return quiet ? 0.0f : (float)G.menu.vol[0] * 0.1f;
}

/* OPTION > VOLUME's levels into the mixer (each frame, and at once as the volume screen changes one, before its sound) */
void app_volume_now(void) {
  snd_set_volume(master_level(), (float)G.menu.vol[1] * 0.1f, (float)G.menu.vol[3] * 0.1f);
  snd_set_balance((float)G.menu.vol[4] * 0.2f, (float)G.menu.vol[5] * 0.2f); /* (its ENGINE and TURBO rows: 5 = 1.0) */
  snd_set_traffic((float)G.menu.vol[6] * 0.2f); /* (its TRAFFIC row: 5 = the arcade's level) */
  snd_set_tires((float)G.menu.vol[7] * 0.2f); /* (its TIRES row: 5 = the arcade's level) */
#ifndef FURA_LITE
  snd_set_others((float)G.menu.vol[8] * 0.2f); /* (its OTHER CARS row) */
#endif
}

float app_bgm_level(void) {
  /* (the menus' own music at MENU MUSIC VOLUME, issue 175: not a race song MUSIC TEST or the BGM select plays) */
  const float menu = G.in_menu && menu_bgm_is_menus(&G.menu) ? (float)G.menu.menu_vol * 0.1f : 1.0f;
  return (G.in_menu ? menu : menu_bgm_level(&G.menu)) * master_level() * (float)G.menu.vol[2] * 0.1f * music_gain(); /* (a music pack's song: as loud as the player set it) */
}

/* the menus' songs (entry to select, the BGM select, MUSIC TEST) come up in half the time of a race's */
float app_bgm_fade(void) { return G.in_menu ? 0.15f : 0.3f; }

/* The 10-in-a-row's own music (getTenRoundBgm10, main 0x857ed60: the table at 0x9335240): a loop of data/sound/bgm/ten_<set><n> by level
 * and the rivals beaten, the next one started as each rival goes, crossfaded in (bgm_next). Levels 1..5 are
 * the sets d, e, a, b, c (Just Flat Out, Midnight Sanctuary, Nip And Tuck Race, Highway Obsession, Adrenaline Blowouts), 6..10 the same
 * again; the 32-man level plays the card's songs as the other races do. */
static const char *const TEN_LOOP[5][10] = {
  { "ten_d1", "ten_d2", "ten_d2", "ten_d3", "ten_d3", "ten_d4", "ten_d4", "ten_d5", "ten_d5", "ten_d6" },
  { "ten_e1", "ten_e2", "ten_e2", "ten_e3", "ten_e3", "ten_e4", "ten_e4", "ten_e5", "ten_e6", "ten_e7" },
  { "ten_a1", "ten_a2", "ten_a3", "ten_a4", "ten_a5", "ten_a6", "ten_a7", "ten_a8", "ten_a8", "ten_a9" },
  { "ten_b1", "ten_b2", "ten_b3", "ten_b4", "ten_b5", "ten_b6", "ten_b6", "ten_b7", "ten_b7", "ten_b8" },
  { "ten_c1", "ten_c2", "ten_c3", "ten_c4", "ten_c5", "ten_c6", "ten_c6", "ten_c7", "ten_c7", "ten_c8" },
};
static int ten_music(void) { return !G.in_menu && G.n_ten && !G.menu.finish && G.menu.ten_level >= 0 && G.menu.ten_level < 10; }
/* The 32-man level's music (getTenRoundBgmExtend, main 0x857ec5c: the table at 0x9333380): a song each time 0, 2, 5, 8 .. 29, 30 and 31 rivals are
 * beaten, by the sound source (Maxi 3's, Maximum Tune and 2's, R's), one of two where there are two (0: none). The numbers are lines of the sound
 * source's BGM select list (menu_bgm_line). With RANDOM on the BGM select, as the arcade has no choice there; a song picked plays throughout. */
static const signed char TEN_EXT_LINE[13][3][2] = {
  { { 2, 0 }, { 1, 2 }, { 1, 0 } }, { { 3, 0 }, { 3, 4 }, { 2, 0 } }, { { 17, 0 }, { 6, 9 }, { 5, 0 } },
  { { 4, 0 }, { 11, 0 }, { 8, 0 } }, { { 15, 16 }, { 14, 0 }, { 9, 0 } }, { { 9, 0 }, { 5, 8 }, { 1, 0 } },
  { { 13, 0 }, { 10, 17 }, { 6, 0 } }, { { 1, 0 }, { 7, 16 }, { 4, 0 } }, { { 10, 11 }, { 12, 15 }, { 3, 0 } },
  { { 14, 0 }, { 13, 0 }, { 7, 0 } }, { { 18, 0 }, { 18, 19 }, { 10, 0 } }, { { 19, 0 }, { 20, 22 }, { 11, 0 } },
  { { 20, 0 }, { 21, 23 }, { 12, 0 } },
};
static int ten_ext_music(void) { return !G.in_menu && G.n_ten && !G.menu.finish && G.menu.ten_level == 10 && G.menu.ten_random; }
static const char *ten_ext_song(int beaten) {
  static int stage = -1, pick;
  const int s = beaten >= 31 ? 12 : beaten == 30 ? 11 : beaten < 2 ? 0 : (beaten + 1) / 3;
  const signed char *l = TEN_EXT_LINE[s][menu_bgm_set(&G.menu)];
  if (s != stage) stage = s, pick = l[1] && (rand() >> 4 & 1); /* (clMTRandom over 0..1, once a song) */
  return menu_bgm_line(&G.menu, l[pick && l[1]]);
}
/* the soundtrack's row of TEN_LOOP: the BGM select's pick (menu_state.ten_set, 5 none), else the level's own */
static int ten_row(void) { return G.menu.ten_set >= 0 && G.menu.ten_set < 5 ? G.menu.ten_set : G.menu.ten_level % 5; }

const char *app_bgm(void) {
  if (G.bgm_gap > 0) { /* (a restarted race: a frame of none, so its song starts over from its beginning) */
    G.bgm_gap--;
    return NULL;
  }
  if (ten_music() && G.menu.ten_set == 5) return NULL; /* (NO BGM picked) */
  if (!G.in_menu && !G.menu.finish && (G.epilogue == 3 || (G.epilogue == 1 && hud_demo_held_last()))) return NULL; /* (the song stops as the movie after the last race is held negated, issue 108) */
  if (ten_music() && !G.ten_bgm_off) return TEN_LOOP[ten_row()][0]; /* (the loop it starts on) */
  if (ten_ext_music() && !G.ten_bgm_off) { /* (the song it starts on: kept, the players take the ones after by app_bgm_next) */
    if (G.race_frames <= 1 || !G.ten_first) G.ten_first = ten_ext_song(0);
    return G.ten_first;
  }
  G.ten_first = NULL;
  return !G.in_menu && G.ten_bgm_off && !G.menu.finish ? NULL : menu_bgm(&G.menu, !G.in_menu);
}

/* the loop to follow the one playing: the one of the rivals beaten so far (NULL: none queued) */
const char *app_bgm_next(void) {
  if (ten_ext_music() && !G.ten_bgm_off) {
    static int test = -1; /* test: WMMT_TEN_ROUND=n, a rival beaten every n frames as far as the music goes */
    if (test < 0) test = getenv("WMMT_TEN_ROUND") ? atoi(getenv("WMMT_TEN_ROUND")) : 0;
    const int beaten = test > 0 ? G.race_frames / test : G.ten_bgm_round;
    return beaten > 0 ? ten_ext_song(beaten) : NULL;
  }
  if (!ten_music() || G.ten_bgm_off || G.menu.ten_set == 5) return NULL;
  int beaten = G.ten_bgm_round;
  return TEN_LOOP[ten_row()][beaten < 0 ? 0 : beaten > 9 ? 9 : beaten];
}


/* clRaceThread::race's 10-in-a-row white (clFader): white at once as the race starts and after
 * a beaten rival's still (the "ホワイトアウト", while the next rival loads), then 6 frames on
 * the white-in fades it over 0.5 s (setFade(0, 1, 0.5): 30 frames). The alpha of the white. */
#define TEN_WHITE_HOLD 6
#define TEN_WHITE_FADE 30
static float ten_white_alpha(void) {
  if (!G.ten_white) return 0.0f;
  int t = G.ten_white - 1 - TEN_WHITE_HOLD;
  return t <= 0 ? 1.0f : 1.0f - (float)t / TEN_WHITE_FADE;
}

/* ---- Loading: the course and the car models go up to GL, and are first drawn once (the
 * driver finishes a texture's upload on its first use: wpk_prewarm), while the menus run.
 * A thread of its own does it when main.m starts one (app_loader: a GL context sharing the
 * app's, on the A5X's second core), else the menu frames in their spare time (load_step).
 * What it works on (pack_state, the course's upload and warming) belongs to whoever loads:
 * the menus pause the thread (load_pause) before they touch any of it themselves, and see
 * what is loaded through a copy they take each frame (load_sync). */

/* A car model of the car select once it is in GL (NULL while it is still loading; the
 * FD3S stands in for a missing file). */
static wpk_scene *car_pack(int k) {
  if (k < 0 || k >= NPACKS || G.seen.pack[k] < 0) return &G.fd3s;
  return G.seen.pack[k] == 1 ? &G.packs[k] : NULL;
}

/* Tell the menus what is loaded (they see it at their next load_sync): GL is done with it
 * first, as a second context must not use what it has not finished. */
static void pack_set(int k, int state) {
  if (state == 1) glFinish();
  G.pack_state[k] = (signed char)state;
  pthread_mutex_lock(&G.load_mx);
  G.pub.pack[k] = (signed char)(state == 1 || state == -1 ? state : 0);
  pthread_mutex_unlock(&G.load_mx);
}
static void track_set(int state) {
  if (state) glFinish();
  G.track_ready = state;
  if (!state) G.start_ready = 0;
  pthread_mutex_lock(&G.load_mx);
  G.pub.track = state;
  G.pub.start = G.start_ready;
  pthread_mutex_unlock(&G.load_mx);
}
static void start_set(int course1) {
  glFinish();
  G.start_ready = course1;
  pthread_mutex_lock(&G.load_mx);
  G.pub.start = course1;
  pthread_mutex_unlock(&G.load_mx);
}

/* The menus take the loading's news, and hand it what they want next (w, or NULL to keep
 * the last); outside a race and while the app is up the thread may load. */
static void load_sync(const load_wants *w) {
  pthread_mutex_lock(&G.load_mx);
  G.seen = G.pub;
  if (w) G.wants = *w;
  G.loader |= G.loader_up; /* the frames stop loading before the thread starts */
  G.load_run = G.loader && G.in_menu && !G.away;
  G.load_idle = 0;
  pthread_cond_broadcast(&G.load_cv);
  pthread_mutex_unlock(&G.load_mx);
}

/* Stop the thread after the step it is in (a texture or a few first draws): the loading
 * state is the menus' until their next load_sync. */
static void load_pause(void) {
  pthread_mutex_lock(&G.load_mx);
  G.load_run = 0;
  while (G.load_busy) pthread_cond_wait(&G.load_cv, &G.load_mx);
  pthread_mutex_unlock(&G.load_mx);
}

/* The loading's own framebuffer of one pixel, in each GL context (0 the app's, 1 the
 * thread's): it draws there, so the screen's is done with by then (no second pass over it
 * on the tile GPU). */
static GLuint load_fb(int ctx) {
  static GLuint fb[2];
  if (!fb[ctx]) {
    GLuint rb;
    glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGB565, 1, 1);
    glGenFramebuffers(1, &fb[ctx]);
    glBindFramebuffer(GL_FRAMEBUFFER, fb[ctx]);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
  }
  return fb[ctx];
}

/* first draws per step (a car model's, the course's), and the bytes of the course a step
 * hands to GL: a step is a few ms at most, and each ends with a glFlush. A first draw cost
 * up to 20 ms on the iPad (push56, the driver's mipmaps); 12 of them in a step held the
 * menus' frames for 160 ms, the app's GL waiting for the thread's. */
#define WARM_STEP 1
#define WARM_STEP_COURSE 1
#define TRACK_STEP_BYTES (128 * 1024)

/* car model k's file in data_dir, without .wpk */
static const char *pack_name(int k) {
  static char name[2][128];
  static int i;
  i ^= 1;
  if (k < CARDB_NPACKS) snprintf(name[i], sizeof name[i], "cars/%s", CARDB_PACKS[k]);
  else if (k < TEN_PACK0) snprintf(name[i], sizeof name[i], "chara/%s", RIVALDB_CHARA[k - CARDB_NPACKS]);
#ifndef FURA_LITE
  else if (k >= CARDLC_PACK0) snprintf(name[i], sizeof name[i], "of car pack %d", k - CARDLC_PACK0); /* (its file: cardlc_model) */
#endif
  else { /* (CHARA_NIS_BCNR33_YUJI: chara/nis_bcnr33_yuji) */
    int n = snprintf(name[i], sizeof name[i], "chara/%s", TENDB_CHAR[k - TEN_PACK0].name + 6);
    for (int c = 6; c < n && c < (int)sizeof name[i]; ++c)
      if (name[i][c] >= 'A' && name[i][c] <= 'Z') name[i][c] += 'a' - 'A';
  }
  return name[i];
}

/* whether the data has 10-in-a-row character j's own pack (data from before 1.2.3 has not: the car select's model of its type, as before) */
static int ten_pack_have(int j) {
  static signed char have[TENDB_NCHAR];
  if (!have[j]) {
    char path[1200];
    snprintf(path, sizeof path, "%s/%s.wpk", G.data_dir, pack_name(TEN_PACK0 + j));
    struct stat st;
    have[j] = (stat(path, &st) == 0) ? 1 : -1;
  }
  return have[j] > 0;
}

/* One step of loading pack k: opening it, one texture or buffer of it, or first-drawing a
 * few of its batches (so its first turn on the carousel does not stall). */
static void pack_step(int k, int ctx) {
  wpk_scene *s = &G.packs[k];
  if (G.pack_state[k] == 0) {
    char path[1200];
    snprintf(path, sizeof path, "%s/%s.wpk", G.data_dir, pack_name(k));
#ifndef FURA_LITE
    if (k >= CARDLC_PACK0) snprintf(path, sizeof path, "%s", cardlc_model(k - CARDLC_PACK0));
#endif
    if (wpk_open(s, path) != 0) {
      fprintf(stderr, "no %s, the FD3S stands in\n", path);
      pack_set(k, -1);
      return;
    }
#ifndef FURA_LITE
    if (k >= CARDLC_PACK0) { /* (the reflections' picture, the arcade's, which no car pack may bring: from the car it drives as) */
      snprintf(path, sizeof path, "%s/%s.wpk", G.data_dir, pack_name(cardb_base_pack(k)));
      wpk_borrow(s, path);
    }
#endif
    s->two_sided = 1;
    s->skip_paints = 1; /* paint_step, for the car under the cursor */
    pack_set(k, 2);
  } else if (G.pack_state[k] == 2) {
    if (wpk_upload(s, 1)) pack_set(k, 3);
  } else if (G.pack_state[k] == 3) {
    glBindFramebuffer(GL_FRAMEBUFFER, load_fb(ctx));
    render_warm_begin();
    if (!wpk_warm(s, WARM_STEP)) {
      pack_set(k, 1);
      fprintf(stderr, "car model %s ready\n", pack_name(k));
    }
  }
}

static void paint_set(int k, int state) {
  if (state == 1) glFinish();
  G.paint_state[k] = (signed char)state;
  pthread_mutex_lock(&G.load_mx);
  G.pub.paint[k] = (signed char)(state == 1);
  pthread_mutex_unlock(&G.load_mx);
}

/* One step of loading the other paints of pack k (in GL already without them): one texture,
 * or first-drawing a few. A car's model is a third of its pack, its other paints the rest:
 * all 47 with all their paints did not fit with the course (iOS warned, and the car select
 * dropped the far makers' models and loaded them again and again). */
static void paint_step(int k, int ctx) {
  wpk_scene *s = &G.packs[k];
  if (G.paint_state[k] == 0 || G.paint_state[k] == 2) {
    if (G.paint_state[k] == 0) paint_set(k, 2);
    if (wpk_upload_paints(s, 1)) paint_set(k, 3);
  } else if (G.paint_state[k] == 3) {
    glBindFramebuffer(GL_FRAMEBUFFER, load_fb(ctx));
    render_warm_begin();
    if (!wpk_warm_paints(s, WARM_STEP)) paint_set(k, 1);
  }
}

/* In the menus, once the course and the car models are up: first-draw the map, so the race
 * does not stall on a texture's first use when the car comes fast into a new part of it.
 * First what the race's first frames draw (the sky, the traffic's models, the map and its
 * arrow boards in reach of w's course's start with the race's own warming margin: the
 * race's title page waits for that, start_set), then the rest, nearest that start first.
 * 0 once it all is. */
static int warm_step(const load_wants *w, int ctx) {
  glBindFramebuffer(GL_FRAMEBUFFER, load_fb(ctx));
  render_warm_begin();
  const float *at = START[w->course];
  int n = lights_warm();
  if (!n) n = wpk_warm(&G.sky[G.track_zone], WARM_STEP_COURSE);
  for (int k = 0; !n && k < CAR_TRAFFIC_MODELS; ++k) n = wpk_warm(&G.traffic[k], WARM_STEP_COURSE);
  if (!n) n = wpk_warm_near(&G.track, at, WARM_MARGIN, WARM_STEP_COURSE, &G.rp);
  if (!n) n = wpk_warm_near(&G.arrows[G.track_zone], at, WARM_MARGIN, WARM_STEP_COURSE, &G.rp);
  if (!n && G.start_ready != w->course + 1) start_set(w->course + 1);
  if (!n) n = wpk_warm_near(&G.track, at, 0, WARM_STEP_COURSE, NULL);
  if (!n) n = wpk_warm_near(&G.arrows[G.track_zone], at, 0, WARM_STEP_COURSE, NULL);
  return n;
}

static const cardb_color *chosen_color(void) {
  /* the colour in its own paint, or the special colour the card wears (the car's custom colours, cardb.h) */
  static cardb_color wear;
  const cardb_car *car = &CARDB_CARS[G.menu.maker][G.menu.car];
  int cc = menu_ccolor(&G.menu);
  wear = car->colors[G.menu.color];
  if (cc > 0 && cc <= car->ncustom) {
    wear.swatch = car->custom[cc - 1].swatch;
    wear.name = car->custom[cc - 1].name;
    wear.paint = car->custom[cc - 1].paint;
    wear.pack = car->colors[0].pack; /* (the special paints are in the first colour's model: a colour from another one, the Evo VIII's white, had the wrong paint, issue 91) */
  }
  return &wear;
}

/* The player's car in its aero set (cars/<pack>_aeroA..C.wpk, tools/stage/pack_cars.py
 * --aero), on the stock model's textures: loaded whole as a race starts (half a MB of
 * buffers), kept till another car or set is chosen. NULL: the stock model. */
static int aero_load(wpk_scene *s, int pack, int set) {
  wpk_scene *base = car_pack(pack);
  if (!set || !base || pack >= CARDB_NPACKS) return 0;
  char path[1200];
  snprintf(path, sizeof path, "%s/%s_aero%c.wpk", G.data_dir, pack_name(pack), 'A' + set - 1);
  if (wpk_open(s, path) != 0) {
    fprintf(stderr, "no %s\n", path);
    return 0;
  }
  s->two_sided = 1;
  wpk_share(s, base);
  wpk_upload(s, (size_t)-1);
  wpk_share_sync(s);
  wpk_warm(s, 1 << 20);
  return 1;
}

static wpk_scene *aero_model(int pack, int set) {
  if (set != G.aero_set || pack != G.aero_pack) {
    if (G.aero_set) wpk_free(&G.aero);
    G.aero_set = 0;
    if (!aero_load(&G.aero, pack, set)) return NULL;
    G.aero_pack = pack;
    G.aero_set = set;
  }
  return G.aero_set ? &G.aero : NULL;
}

/* the dress-up screens' aero cars: those the scene shows loaded (on the stock model, which
 * the scene keeps in), all freed once no scene shows one; NULL while one is not in */
static int menu_aero_find(int pack, int set) {
  for (int k = 0; k < MENU_AERO_SLOTS; ++k)
    if (G.menu_aero_in[k] && G.menu_aero_pack[k] == pack && G.menu_aero_set[k] == set) return k;
  return -1;
}

/* car pack `pack` in aero set `set` loaded into a free slot (if not in, and one is free) */
static void menu_aero_want(int pack, int set) {
  if (set < 1 || set > 3 || !car_pack(pack) || menu_aero_find(pack, set) >= 0) return;
  for (int k = 0; k < MENU_AERO_SLOTS; ++k)
    if (!G.menu_aero_in[k]) {
      G.menu_aero_pack[k] = pack, G.menu_aero_set[k] = set;
      G.menu_aero_in[k] = aero_load(&G.menu_aero[k], pack, set) ? 1 : -1;
      return;
    }
}

/* the R35's scene cars show no body parts, whatever the save holds (pack_no_bodyparts): the scene is the menu's of this frame, filled again the next */
static void scene_mask_bodyparts(const menu_scene *cs) {
  menu_scene *s = (menu_scene *)cs;
  for (int i = 0; s && i < s->n; ++i)
    if (pack_no_bodyparts(s->cars[i].pack)) s->cars[i].aero = s->cars[i].bonnet = s->cars[i].wing = s->cars[i].mirror = s->cars[i].vinyl = 0;
}

/* those not among the n let go */
static void menu_aero_only(const int *pack, const int *set, int n) {
  for (int k = 0; k < MENU_AERO_SLOTS; ++k) {
    int keep = 0;
    for (int j = 0; j < n; ++j) keep |= G.menu_aero_pack[k] == pack[j] && G.menu_aero_set[k] == set[j];
    if (G.menu_aero_in[k] && !keep) {
      if (G.menu_aero_in[k] == 1) wpk_free(&G.menu_aero[k]);
      G.menu_aero_in[k] = 0;
    }
  }
}

static void menu_aero_sync(const menu_scene *s) {
  scene_mask_bodyparts(s);
  int pack[MENU_AERO_SLOTS], set[MENU_AERO_SLOTS], n = 0;
  for (int i = 0; s && i < s->n; ++i) {
    int a = s->cars[i].aero, dup = 0;
    if (a < 1 || a > 3 || !car_pack(s->cars[i].pack)) continue;
    for (int j = 0; j < n; ++j) dup |= pack[j] == s->cars[i].pack && set[j] == a;
    if (!dup && n < MENU_AERO_SLOTS) pack[n] = s->cars[i].pack, set[n++] = a;
  }
  /* those no longer shown let go, then those shown and not in loaded into the free slots */
  menu_aero_only(pack, set, n);
  for (int j = 0; j < n; ++j) menu_aero_want(pack[j], set[j]);
}

static wpk_scene *menu_aero(int pack, int set) {
  int k = menu_aero_find(pack, set);
  return k >= 0 && G.menu_aero_in[k] == 1 ? &G.menu_aero[k] : NULL;
}

/* The gem cars' menu body (car.lua's BodyMenuIGB, gullanm_body.igb: clCarModelData::constructBody gives it to every menu car, the race's
 * BodyIGB): its row of GULLDB, or -1 (another car, or the aero sets B and C it has not) */
static int gull_row(int pack, int aero) {
  for (int k = 0; k < GULLDB_N; ++k)
    if (GULLDB[k].pack == pack && GULLDB[k].body == aero) return k;
  return -1;
}

/* its scene, on the stock pack's textures, asked for the first time it is shown and kept (six at most, a MB each, aero A's 9): NULL none, or not in
 * yet (the stock body meanwhile). The loading's steps bring it in (gull_step): loaded in the menu's draw it held that frame, 7 ms here (issue 153). */
static wpk_scene *gull_model(int pack, int aero) {
  const int k = gull_row(pack, aero);
  wpk_scene *base = k >= 0 ? car_pack(pack) : NULL;
  if (!base) return NULL;
  if (!G.gull_in[k]) G.gull_in[k] = 2;
  return G.gull_in[k] == 1 ? &G.gull[k] : NULL;
}

/* One step of a gull wing body asked for (gull_in 2 open, 3 its batches, 4 their first draws, 1 in): 0 if none is waiting */
static int gull_step(int ctx) {
  for (int k = 0; k < GULLDB_N; ++k) {
    const int st = G.gull_in[k], pack = GULLDB[k].pack;
    if (st < 2 || pack < 0 || pack >= NPACKS || G.pack_state[pack] != 1) continue;
    wpk_scene *g = &G.gull[k];
    if (st == 2) {
      char path[1200];
      snprintf(path, sizeof path, "%s/%s%s_gull.wpk", G.data_dir, pack_name(pack), GULLDB[k].body ? "_aeroA" : "");
      if (wpk_open(g, path) == 0) {
        g->two_sided = 1;
        wpk_share(g, &G.packs[pack]);
        G.gull_in[k] = 3;
      } else {
        G.gull_in[k] = -1;
        fprintf(stderr, "no %s: the stock body in the menus\n", path);
      }
    } else if (st == 3) {
      if (wpk_upload(g, 1)) wpk_share_sync(g), G.gull_in[k] = 4;
    } else {
      glBindFramebuffer(GL_FRAMEBUFFER, load_fb(ctx));
      render_warm_begin();
      if (!wpk_warm(g, WARM_STEP)) {
        glFinish();
        G.gull_in[k] = 1;
      }
    }
    return 1;
  }
  return 0;
}

/* the doors at time t (s): each one's turn about its pivot (the keys' slerp, one every 1/60 s, held at the last: igTransformSequence1_5, the
 * arcade's times run past it), as GL matrices in the car's frame */
static void gull_doors_at(int pack, int aero, float t, float out[2][16]) {
  const int k = gull_row(pack, aero);
  for (int d = 0; d < 2; ++d) {
    float *m = out[d];
    memset(m, 0, 16 * sizeof *m);
    m[0] = m[5] = m[10] = m[15] = 1;
    if (k < 0) continue;
    float f = t * 60.0f;
    if (f < 0) f = 0;
    if (f > GULL_KEYS - 1) f = GULL_KEYS - 1;
    int i = (int)f;
    if (i > GULL_KEYS - 2) i = GULL_KEYS - 2;
    const float u = f - (float)i, *a = GULLDB[k].key[d][i], *b = GULLDB[k].key[d][i + 1];
    const float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], sgn = dot < 0 ? -1.0f : 1.0f;
    float q[4], n = 0;
    for (int c = 0; c < 4; ++c) q[c] = a[c] * (1 - u) + sgn * b[c] * u, n += q[c] * q[c];
    n = 1.0f / sqrtf(n);
    const float x = q[0] * n, y = q[1] * n, z = q[2] * n, w = q[3] * n;
    /* columns: the rotation (Alchemy's quaternion makes a row-vector matrix: the transpose of the usual one here), then the pivot p back
     * where it was (p - R p) */
    m[0] = 1 - 2 * (y * y + z * z), m[4] = 2 * (x * y + z * w), m[8] = 2 * (x * z - y * w);
    m[1] = 2 * (x * y - z * w), m[5] = 1 - 2 * (x * x + z * z), m[9] = 2 * (y * z + x * w);
    m[2] = 2 * (x * z + y * w), m[6] = 2 * (y * z - x * w), m[10] = 1 - 2 * (x * x + y * y);
    const float *p = GULLDB[k].pivot[d];
    for (int r = 0; r < 3; ++r) m[12 + r] = p[r] - (m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2]);
  }
}

/* Dress-up wheels (menu_state.wheel's value; wheels/<name>_<set>.wpk, tools/stage/
 * pack_cars.py --wheels, a few hundred KB each), WHEEL_SLOTS of them in GL, the one wanted
 * least lately let go for another. wheel_slot finds or opens one's slot (-1 for the car's
 * own, or no slot free of `keep`); wheel_load_step takes it a texture or buffer, then a
 * first draw, further (1 once ready). */
static int wheel_find(int wheel) {
  for (int k = 0; wheel && k < WHEEL_SLOTS; ++k)
    if (G.wheel_state[k] != WHEEL_FREE && G.wheel_id[k] == wheel) return k;
  return -1;
}

static int wheel_slot(int wheel, const int *keep, int n_keep) {
  int k = wheel_find(wheel), set;
  if (k >= 0 || !wheel) return k;
  const char *name = menu_wheel_pack(wheel, &set);
  if (!name) return -1;
  for (int i = 0; i < WHEEL_SLOTS; ++i) {
    int kept = G.wheel_state[i] != WHEEL_FREE && G.wheel_id[i] == G.wheel_shown;
    for (int j = 0; j < n_keep; ++j) kept |= G.wheel_state[i] != WHEEL_FREE && G.wheel_id[i] == keep[j];
    if (!kept && (k < 0 || G.wheel_state[i] == WHEEL_FREE || (G.wheel_state[k] != WHEEL_FREE && G.wheel_used[i] < G.wheel_used[k])))
      k = i;
  }
  if (k < 0) return -1;
  if (G.wheel_state[k] != WHEEL_FREE && G.wheel_state[k] != WHEEL_MISSING) wpk_free(&G.wheel[k]);
  char path[1200];
  snprintf(path, sizeof path, "%s/wheels/%s_%d.wpk", G.data_dir, name, set);
  G.wheel_id[k] = wheel;
  G.wheel_state[k] = wpk_open(&G.wheel[k], path) == 0 ? WHEEL_UP : WHEEL_MISSING;
  if (G.wheel_state[k] == WHEEL_MISSING) fprintf(stderr, "no %s\n", path);
  return k;
}

static int wheel_load_step(int k) {
  if (G.wheel_state[k] == WHEEL_UP && wpk_upload(&G.wheel[k], 1)) G.wheel_state[k] = WHEEL_WARM;
  else if (G.wheel_state[k] == WHEEL_WARM) {
    GLint screen_fb = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &screen_fb);
    glBindFramebuffer(GL_FRAMEBUFFER, load_fb(0));
    render_warm_begin();
    if (!wpk_warm(&G.wheel[k], 1)) G.wheel_state[k] = WHEEL_READY;
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)screen_fb);
  }
  return G.wheel_state[k] == WHEEL_READY;
}

/* the wheel's model in GL, loaded whole now if it is not (the race's start); NULL for the
 * car's own or a missing file */
static wpk_scene *wheel_model(int wheel) {
  int k = wheel_slot(wheel, NULL, 0);
  if (k < 0) return NULL;
  while (G.wheel_state[k] == WHEEL_UP || G.wheel_state[k] == WHEEL_WARM) wheel_load_step(k);
  G.wheel_used[k] = ++G.wheel_tick;
  return G.wheel_state[k] == WHEEL_READY ? &G.wheel[k] : NULL;
}

/* The menus' wheels: those of the cars on show, then those the screen may show next
 * (menu_wheel_next), get a slot; one step of loading a frame goes to the first not ready.
 * On the dress-up screens a car whose wheel is still loading shows the one shown before
 * (the change screen's cursor does not wait), or till there is none its own; elsewhere the
 * car's wheel loads whole at once, as before. */
#define WHEEL_WANTS 12
static void wheel_sync(menu_scene *shown) {
  int want[WHEEL_WANTS], n = 0;
  if (G.menu.screen != MENU_TG_WHEEL && G.menu.screen != MENU_TG_WEAR && G.menu.screen != MENU_TG_GET)
    for (int i = 0; shown && i < shown->n; ++i)
      if (shown->cars[i].wheel) wheel_model(shown->cars[i].wheel);
  for (int i = 0; shown && i < shown->n && n < WHEEL_WANTS; ++i)
    if (shown->cars[i].wheel) want[n++] = shown->cars[i].wheel;
  n += menu_wheel_next(&G.menu, want + n, WHEEL_WANTS - n);
  int stepped = 0, opened = 0;
  for (int i = 0; i < n; ++i) {
    int k = wheel_find(want[i]);
    if (k < 0 && !opened) k = wheel_slot(want[i], want, n), opened = 1; /* (a file a frame) */
    if (k < 0) continue;
    G.wheel_used[k] = ++G.wheel_tick;
    if (!stepped && G.wheel_state[k] != WHEEL_READY && G.wheel_state[k] != WHEEL_MISSING) {
      wheel_load_step(k);
      stepped = 1;
    }
  }
  for (int i = 0; shown && i < shown->n; ++i) {
    int w = shown->cars[i].wheel, k = wheel_find(w);
    if (!w || (k >= 0 && G.wheel_state[k] == WHEEL_READY)) G.wheel_shown = w;
    else if (wheel_find(G.wheel_shown) >= 0 && G.wheel_state[wheel_find(G.wheel_shown)] == WHEEL_READY) shown->cars[i].wheel = G.wheel_shown;
    else shown->cars[i].wheel = 0;
  }
}

/* A wheel's GET screen model (wheels/<menu3d>.wpk, pack_cars.py --wheels), in GL while the
 * screen is up (0: let it go). NULL if missing. */
static wpk_scene *get_wheel_model(int wheel) {
  if (wheel != G.get_wheel_id) {
    if (G.get_wheel_ok) wpk_free(&G.get_wheel);
    G.get_wheel_ok = 0;
    G.get_wheel_id = wheel;
    const char *name = menu_wheel_get(wheel);
    char path[1200];
    if (name) {
      snprintf(path, sizeof path, "%s/wheels/%s.wpk", G.data_dir, name);
      if (wpk_open(&G.get_wheel, path) != 0) {
        fprintf(stderr, "no %s\n", path);
      } else {
        wpk_upload(&G.get_wheel, (size_t)-1);
        wpk_warm(&G.get_wheel, 1 << 20);
        G.get_wheel_ok = 1;
      }
    }
  }
  return G.get_wheel_ok ? &G.get_wheel : NULL;
}

/* a menu screen's own model (data/<name>), in GL while its screen is up (want 0: let it go); ok: 0 not in GL, 1 there, -1 missing */
static void model_sync(wpk_scene *w, int *ok, const char *name, int want) {
  if (!want) {
    if (*ok > 0) wpk_free(w);
    *ok = 0;
  } else if (!*ok) {
    char path[1200];
    snprintf(path, sizeof path, "%s/%s", G.data_dir, name);
    if (wpk_open(w, path) != 0) {
      fprintf(stderr, "no %s\n", path);
      *ok = -1;
      return;
    }
    wpk_upload(w, (size_t)-1);
    wpk_warm(w, 1 << 20);
    *ok = 1;
  }
}

/* that wheel on a car of pack `pack` in aero set `aero` (src/carwheel.h), once in GL */
static void draw_wheels(int wheel, int pack, int aero, const mat4 *vp, const mat4 *model, const float *eye,
                        int pass, render_params *rp) {
  int k = wheel_find(wheel);
  if (k >= 0 && G.wheel_state[k] == WHEEL_READY && pack >= 0 && pack < CARDB_NPACKS && aero >= 0 && aero <= 3)
    wpk_draw_wheels(&G.wheel[k], vp, model, eye, pass, rp, CARWHEEL[pack][aero]);
}

/* the car wears that wheel: its WPK_CTIRE tyres show */
static int wheel_on(int wheel) {
  int k = wheel_find(wheel);
  return k >= 0 && G.wheel_state[k] == WHEEL_READY;
}

/* The car select's model of the rival's ECarType (its first colour): its tyres, and its
 * look when the rival's own model is missing; -1 for no rival. */
/* rival rows: RIVALDB's, then the 10-in-a-row's characters (TENDB_CHAR) after them;
 * TEN_FIRST stands for the chosen level's rivals (rival_rows) */
#define RACE_ROWS CAR_TEN_RIVALS
#define TEN_ROW(ch) (RIVALDB_N + (ch))
#define TEN_FIRST TEN_ROW(TENDB_NCHAR)
/* the 10-in-a-row's courses (clEffTenCourseType) by city, and the time attack's course of
 * each (its map name and city; the race's own start comes from GetTenFightRaceField) */
static const int TEN_CITY[10] = { CAR_TOKYO, CAR_TOKYO, CAR_TOKYO, CAR_TOKYO, CAR_TOKYO, CAR_TOKYO,
                                  CAR_NAGOYA, CAR_OSAKA, CAR_HAKONE, CAR_FUKUOKA };
static const int TEN_TA_COURSE[10] = { 0, 1, 2, 3, 4, 5, 6, 7, 9, 8 };
static int ten_ta_course(void) { return TEN_TA_COURSE[menu_ten_course(&G.menu)]; }

/* the race's rival: the story's chosen episode's (the rival select's story_pick) once on its
 * title page, else a test's (WMMT_RIVAL) or none */
/* The story ending's cars (clRaceThread::initEnding: clEffStoryType 111's getCar, model 247 the
 * 964 RS "Blackbird", ECarType 1, twice; getChara 109 and 108), on its series 145 */
#define ENDING_SERIES 145
static const int ENDING_CHARA[2] = { 109, 108 };
static int ending_row(void) {
  for (int i = 0; i < RIVALDB_N; ++i)
    if (RIVALDB[i].model == 247) return i;
  /* (the export build has no 964 in its story: its ending's car is the one its movie table gives select 111, Shima's Z33) */
  for (int k = 0; k < STORYMOVIE_N; ++k)
    if (STORYMOVIE[k].select == 111 && STORYMOVIE[k].cars[0] > 0)
      for (int i = 0; i < RIVALDB_N; ++i)
        if (RIVALDB[i].type == STORYMOVIE[k].cars[0]) return i;
  return -1;
}

static int story_rival(void) {
  if (G.menu.ending == 2 && G.menu.screen == MENU_PRE) return ending_row();
  if (G.menu.game == MENU_GAME_TEN && G.menu.screen == MENU_PRE) return TEN_FIRST;
  if (G.menu.game != MENU_GAME_STORY || G.menu.screen != MENU_PRE || G.menu.story_pick < 0) return G.rival_env;
  int pick = G.menu.story_pick;
#ifdef WMMT_EGL
  if (getenv("WMMT_STORY_SEL")) pick = atoi(getenv("WMMT_STORY_SEL")); /* test: this story select */
#endif
  for (int i = 0; i < RIVALDB_N; ++i)
    if (RIVALDB[i].select == pick && RIVALDB[i].race == G.story_race && RIVALDB[i].slot == 0) return i;
  return G.rival_env;
}

/* The rivals of the race whose first rival is RIVALDB row `first`: it and the rows after it
 * of the same select and race (clEffStoryType: up to 3 in a race). */
static int rival_rows(int first, int rows[RACE_ROWS]) {
  int n = 0;
  if (first == TEN_FIRST) { /* the 10-in-a-row level's (CharacterSet10) */
    int lv = G.menu.ten_level;
    for (int i = 0; i < TENDB_RIVALS[lv]; ++i) rows[n++] = TEN_ROW(TENDB_SET[lv][i]);
#ifdef WMMT_EGL
    if (getenv("WMMT_TEN_FIRST")) { /* test: this character (TENDB_CHAR index) races first */
      int want = TEN_ROW(atoi(getenv("WMMT_TEN_FIRST")));
      for (int i = 1; i < n; ++i)
        if (rows[i] == want) rows[i] = rows[0], rows[0] = want;
    }
#endif
    return n;
  }
  for (int i = first; first >= 0 && i < RIVALDB_N && n < CAR_RIVALS; ++i) {
    if (RIVALDB[i].select != RIVALDB[first].select || RIVALDB[i].race != RIVALDB[first].race) break;
    rows[n++] = i;
  }
  return n;
}

/* The select's next race after `race` (-1 none): its first rival's RIVALDB row. */
static int story_next_race(int select, int race) {
  for (int i = 0; i < RIVALDB_N; ++i)
    if (RIVALDB[i].select == select && RIVALDB[i].race == race + 1 && RIVALDB[i].slot == 0) return i;
  return -1;
}

static int rival_type(int rival) {
  return rival >= TEN_ROW(0) ? TENDB_CHAR[rival - TEN_ROW(0)].type : RIVALDB[rival].type;
}

static int rival_base(int rival, int *paint) {
  *paint = 0;
  if (rival < 0 || rival >= TEN_ROW(TENDB_NCHAR)) return -1;
  for (int mk = 0; mk < CARDB_ALL; ++mk)
    for (int i = 0; i < CARDB_NCARS[mk]; ++i)
      for (int j = 0; j < CARDB_CARS[mk][i].ncolors; ++j)
        if (CARDB_CARS[mk][i].colors[j].type == rival_type(rival)) {
          *paint = CARDB_CARS[mk][i].colors[j].paint;
          return CARDB_CARS[mk][i].colors[j].pack;
        }
  return -1;
}

/* The rival's look: its own model (data/chara), else rival_base's; -1 for no rival. */
static int rival_look(int rival, int *paint) {
  int base = rival_base(rival, paint);
  int chara = rival >= TEN_ROW(0) ? TENDB_CHAR[rival - TEN_ROW(0)].chara : RIVALDB[rival].chara;
  if (chara < 0 && rival >= TEN_ROW(0) && ten_pack_have(rival - TEN_ROW(0))) return *paint = 0, TEN_PACK0 + rival - TEN_ROW(0);
  if (chara < 0) return base; /* (a rival whose type the car select lacks, Export's Shima as a Z33 for the Gemballa, still has its own model) */
  *paint = 0;
  return CARDB_NPACKS + chara;
}

/* What the menus want loaded: the car models, most wanted first. The cars on screen, then
 * the makers up to half the list away from the one on show (or under the maker select's
 * cursor), nearest first, each its carousel (every car's first colour) before its other
 * colours; after a memory warning no further than its neighbours. Up to the car select's
 * end (the attract loop and the boot logos included) the cars on screen and the maker on
 * show come before the course (`first` of them), so that the car select finds them in; in
 * the car select the other models come before warming the course too. */
#define CARDLC_NEAR 6 /* car packs: no further than this from the one in front (the ring shows 8), as there may be a hundred of 20 to 30 MB each */
static void load_wants_now(const menu_scene *shown, load_wants *w) {
  unsigned char listed[NPACKS] = { 0 };
  w->n = 0;
  /* the OPTION screen loads as the screen it came from, the save screens as the maker select ahead */
  int ahead = G.menu.screen == MENU_SAVE || G.menu.screen == MENU_HAVE || G.menu.screen == MENU_NAME ||
              (G.menu.screen == MENU_OPTION && G.menu.opt_from == MENU_SAVE);
  int screen = G.menu.screen == MENU_OPTION || ahead ? MENU_MAKER : G.menu.screen;
  int sel = ahead ? G.menu.maker : G.menu.screen == MENU_OPTION ? G.menu.opt_sel : G.menu.sel;
#define WANT(k)                                                     \
  if ((k) >= 0 && (k) < NPACKS && !listed[k] && !((k) >= CARDLC_PACK0 && G.menu.screen == MENU_DLC)) { \
    listed[k] = 1;                                                  \
    w->order[w->n++] = (k);                                         \
  }
  for (int i = 0; shown && i < shown->n; ++i) WANT(shown->cars[i].pack);
  /* a save picked (HAVE, its GARAGE): its cars next, the one on view first, before the
   * course (a blank garage waited for the whole course) */
  int owned = G.menu.screen == MENU_HAVE || G.menu.screen == MENU_GARAGE;
  /* (after a memory warning only the one on view: the others were freed again at once) */
  for (int i = 0; owned && i < (G.low_memory ? 1 : G.menu.n_own); ++i) {
    int k = (i + (G.menu.own_view > 0 ? G.menu.own_view : 0)) % G.menu.n_own;
    const menu_own *o = &G.menu.own[k];
    if (cardb_is_custom(o->maker) && i > CARDLC_NEAR) continue;
    if (o->maker >= 0 && o->maker < CARDB_ALL && o->car >= 0 && o->car < CARDB_NCARS[o->maker])
      WANT(CARDB_CARS[o->maker][o->car].colors[o->color].pack);
  }
  int n_owned = w->n;
  /* past the car select the chosen car comes first, its paint too (the race title waits for it) */
  int chosen = screen > MENU_COLOR ? chosen_color()->pack : -1;
  int before = w->n;
  WANT(chosen);
  int rows[RACE_ROWS], n_rival = chosen >= 0 ? rival_rows(G.rival, rows) : 0;
  int rival_paint[RACE_ROWS], rival[RACE_ROWS];
  for (int i = 0; i < n_rival; ++i) {
    rival[i] = rival_look(rows[i], &rival_paint[i]);
    WANT(rival[i]);
  }
  int race_cars = w->n - before;
  /* the phone: only the maker on show, each car in its first paint */
  int reach = G.phone ? 0 : G.low_memory ? 1 : CARDB_MAKERS / 2, first = 0;
  int at = screen == MENU_CAR ? sel : G.menu.car;
  const int on_show = screen == MENU_MAKER ? menu_maker_page(&G.menu, sel, &at) : G.menu.maker;
  /* the hidden cars' page, or a car packs' manufacturer's: its cars alone */
  if (on_show >= CARDB_HIDDEN) {
    /* (a page that goes round: from the car in front, or the one it opens on, outwards; the near ones before the course) */
    const int own = cardb_is_custom(on_show), from = own ? cardlc_maker_first(cardlc_maker_of(at)) : 0;
    const int n = own ? cardlc_maker_first(cardlc_maker_of(at) + 1) - from : CARDB_NCARS[on_show];
    /* (after a memory warning the near ones' first paints, and none once the car is chosen) */
    for (int all = 0; all < (G.low_memory ? screen <= MENU_COLOR : G.phone ? 1 : 2); ++all)
      for (int d = 0; d <= (G.low_memory || G.phone || (own && n / 2 > CARDLC_NEAR) ? CARDLC_NEAR : n / 2); ++d) {
        for (int sign = 1; sign >= -1; sign -= 2) {
          const cardb_car *c = &CARDB_CARS[on_show][from + ((at - from + sign * d) % n + n) % n];
          for (int j = 0; j < (all ? c->ncolors : 1); ++j) WANT(c->colors[j].pack);
        }
        if (!all && d <= CARDLC_NEAR) first = w->n;
      }
    reach = -1;
  }
  for (int d = 0; d <= reach; ++d) {
    for (int sign = 1; sign >= -1; sign -= 2) {
      int maker = ((on_show + sign * d) % CARDB_MAKERS + CARDB_MAKERS) % CARDB_MAKERS;
      for (int all = 0; all < (G.phone ? 1 : 2); ++all)
        for (int i = 0; i < CARDB_NCARS[maker]; ++i) {
          const cardb_car *c = &CARDB_CARS[maker][i];
          for (int j = 0; j < (all ? c->ncolors : 1); ++j) WANT(c->colors[j].pack);
        }
    }
    if (d == 0) first = w->n;
  }
#undef WANT
  /* past the car select the cars on screen too (the garage's saved car: a count of the
   * race's cars alone left it behind the whole course, the phone's push108, the iPad's push118) */
  w->first = owned ? n_owned : screen <= MENU_COLOR ? first : before + race_cars;
  /* the boot's screens too: warming the course first (a minute of it) left the car select
   * of a maker not yet in waiting on its whole carousel the first time (push116) */
  w->cars_before_warm = screen <= MENU_COLOR;
  /* the other paints of the car under the cursor (the colour select's), or of the car chosen */
  w->n_paints = 0;
  int car = screen == MENU_CAR ? sel : G.menu.car;
  if (screen >= MENU_CAR && car >= 0 && car < CARDB_NCARS[G.menu.maker]) {
    const cardb_car *c = &CARDB_CARS[G.menu.maker][car];
    for (int j = 0; j < c->ncolors; ++j) {
      int k = c->colors[j].pack, dup = 0;
      for (int i = 0; i < w->n_paints; ++i) dup |= w->paints[i] == k;
      if (!dup && k >= 0 && k < NPACKS) w->paints[w->n_paints++] = k;
    }
  }
  if (chosen >= 0) {
    w->n_paints = 0;
    if (chosen_color()->paint) w->paints[w->n_paints++] = chosen;
    for (int i = 0; i < n_rival; ++i) {
      int dup = rival[i] < 0 || !rival_paint[i] || rival[i] == chosen;
      for (int j = 0; j < w->n_paints; ++j) dup |= w->paints[j] == rival[i];
      if (!dup) w->paints[w->n_paints++] = rival[i];
    }
  }
  /* and the paints of the cars on show (the save's car in GARAGE: not the chosen one, so
   * car_paints_trim freed its paint again and again, NOW LOADING for minutes) */
  for (int i = 0; shown && i < shown->n; ++i) {
    int k = shown->cars[i].pack, dup = !shown->cars[i].paint || k < 0 || k >= NPACKS;
    for (int j = 0; j < w->n_paints; ++j) dup |= w->paints[j] == k;
    if (!dup && w->n_paints < (int)(sizeof w->paints / sizeof w->paints[0])) w->paints[w->n_paints++] = k;
  }
  /* a ghost battle's title page waits for the ghost car's paint, which nothing else asks for */
  if (G.menu.game == MENU_GAME_GHOST && screen == MENU_PRE) {
    int k, paint;
    menu_ghost_look(&G.menu.gb.who, &k, &paint);
    int dup = !paint || k < 0 || k >= NPACKS;
    for (int j = 0; j < w->n_paints; ++j) dup |= w->paints[j] == k;
    if (!dup && w->n_paints < (int)(sizeof w->paints / sizeof w->paints[0])) w->paints[w->n_paints++] = k;
  }
  w->paints_first = screen <= MENU_COLOR || chosen >= 0;
  w->hold_track = G.track_old.n_batch || G.track_old.n_tex;
  w->course = menu_ta_course(&G.menu) >= 0 && menu_ta_course(&G.menu) < CAR_COURSES ? menu_ta_course(&G.menu) : 0; /* (REVERSE's course too) */
}

/* the first of w's paints to load whose model is in GL, or -1 */
static int paint_next(const load_wants *w) {
  for (int i = 0; i < w->n_paints; ++i) {
    int k = w->paints[i];
    if (G.pack_state[k] == 1 && G.paint_state[k] != 1) return k;
  }
  return -1;
}

/* the first of w's car models from..to that is still to load, or -1 */
static int want_next(const load_wants *w, int from, int to) {
  for (int i = from; i < to; ++i) {
    int k = w->order[i];
    if (G.pack_state[k] != 1 && G.pack_state[k] != -1) return k;
  }
  return -1;
}

/* A menu frame's parts (menu_frame), logged when it is slow (issue 153): its loading steps', the slowest's kind. MT3DX_MENUPROF=1: each frame past 12 ms,
 * 2: and every step, 3: every frame. */
static struct { int on; double load_ms, wait_ms, unit_max; int units; const char *kind, *slow_kind; int pack; } MPROF = { -1, 0, 0, 0, 0, "", "", -1 };
static int mprof_on(void) {
  if (MPROF.on < 0) MPROF.on = getenv("MT3DX_MENUPROF") ? atoi(getenv("MT3DX_MENUPROF")) : 0;
  return MPROF.on;
}

/* One step of the loading, in GL context ctx: the cars w wants first, then the course (the
 * race needs it), then the other cars before or after warming the course (load_wants_now).
 * 0 when there is nothing left to do. */
static int load_unit(const load_wants *w, int ctx) {
  int k = want_next(w, 0, w->first);
  MPROF.kind = "?", MPROF.pack = k;
  if (k >= 0) {
    MPROF.kind = "pack first";
    pack_step(k, ctx);
    return 1;
  }
  MPROF.kind = "gull wing body";
  if (gull_step(ctx)) return 1;
  k = paint_next(w);
  MPROF.pack = k;
  if (k >= 0 && w->paints_first) {
    MPROF.kind = G.paint_state[k] == 3 ? "paint warm" : "paint upload";
    paint_step(k, ctx);
    return 1;
  }
  if (!G.track_ready && !w->hold_track) {
    MPROF.kind = "track";
    if (wpk_upload(&G.track, TRACK_STEP_BYTES)) {
      track_set(1);
      fprintf(stderr, "course ready\n");
    }
    return 1;
  }
  k = want_next(w, 0, w->n);
  MPROF.pack = k;
  if (k >= 0 && w->cars_before_warm) {
    MPROF.kind = "pack";
    pack_step(k, ctx);
    return 1;
  }
  if (G.track_ready) {
    MPROF.kind = "course warm";
    if (warm_step(w, ctx)) return 1;
    if (G.track_ready == 1) track_set(2); /* the race's title page waits for this */
  }
  if (k >= 0) {
    MPROF.kind = "pack";
    pack_step(k, ctx);
    return 1;
  }
  k = paint_next(w);
  MPROF.pack = k;
  if (k >= 0) {
    MPROF.kind = G.paint_state[k] == 3 ? "paint warm" : "paint upload";
    paint_step(k, ctx);
    return 1;
  }
  return 0;
}

/* all of pack k, in the app's context (the race's car, chosen before it was in), and its
 * other paints if `paints` */
static void pack_load_now(int k, int paints) {
  load_pause();
  GLint screen_fb = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &screen_fb);
  while (k >= 0 && k < NPACKS && G.pack_state[k] != 1 && G.pack_state[k] != -1) pack_step(k, 0);
  while (paints && k >= 0 && k < NPACKS && G.pack_state[k] == 1 && G.paint_state[k] != 1) paint_step(k, 0);
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)screen_fb);
}

/* whether car model k's paint is in GL as the menus see it (the FD3S standing in has all) */
static int paint_ready(int k, int paint) {
  if (!paint || k < 0 || k >= NPACKS || G.seen.pack[k] < 0) return 1;
  return G.seen.paint[k] == 1;
}

/* whether every car of a car select scene is in GL with its paint (menu_draw3d shows them all or none) */
static int scene_ready(const menu_scene *s) {
  for (int i = 0; s && i < (s->need > 0 && s->need < s->n ? s->need : s->n); ++i)
    if (!car_pack(s->cars[i].pack) || !paint_ready(s->cars[i].pack, s->cars[i].paint)) return 0;
  return 1;
}

/* Free car models: all but the chosen car's (the race), or after a memory warning all
 * but what load_wants_now still wants (w) */
static void car_packs_trim(int keep_near, const load_wants *w) {
  unsigned char want[NPACKS] = { 0 };
  want[chosen_color()->pack] = 1;
  for (int i = 0; w && i < w->n; ++i) want[w->order[i]] = 1; /* (all it asks for: a model wanted and freed is read again and again) */
  int rows[RACE_ROWS], n_rival = rival_rows(G.rival, rows);
  if (G.menu.ending == 2 && G.rival >= 0) rows[0] = rows[1] = G.rival, n_rival = 2;
  for (int i = 0; i < n_rival; ++i) {
    int paint, rival = rival_look(rows[i], &paint);
    if (rival >= 0) want[rival] = 1;
  }
  for (int i = 0; G.dressed && i < G.n_rival; ++i) want[G.rival_pack[i]] = 1;
  if (keep_near && G.phone && G.menu.maker < CARDB_HIDDEN) /* (w asks for the phone's first paints alone) */
    for (int i = 0; i < CARDB_NCARS[G.menu.maker]; ++i) {
      const cardb_car *c = &CARDB_CARS[G.menu.maker][i];
      for (int j = 0; j < c->ncolors; ++j) want[c->colors[j].pack] = 1;
    }
  /* (a look at the thread's state first, so that nothing pauses it when nothing goes) */
  int any = 0;
  for (int k = 0; k < NPACKS; ++k) any |= G.pack_state[k] > 0 && !want[k];
  if (!any) return;
  load_pause();
  for (int k = 0; k < NPACKS; ++k)
    if (G.pack_state[k] > 0 && !want[k]) {
      wpk_free(&G.packs[k]);
      pack_set(k, 0);
      paint_set(k, 0);
    }
  load_sync(NULL);
}

#ifdef FURA_LITE
#define car_dlc_trim(w) ((void)(w))
#else
/* The car packs' models that w does not want go, all but the last few that were wanted (the arcade's cars stay) */
#define CARDLC_SPARE 4
static void car_dlc_trim(const load_wants *w) {
  static unsigned asked[CARDLC_MAX], now;
  ++now;
  for (int i = 0; i < w->n; ++i)
    if (w->order[i] >= CARDLC_PACK0) asked[w->order[i] - CARDLC_PACK0] = now;
  int paused = 0;
  for (;;) {
    int spare = 0, oldest = -1;
    for (int k = CARDLC_PACK0; k < NPACKS; ++k) {
      int used = k == chosen_color()->pack || k == G.race_pack;
      for (int i = 0; G.dressed && i < G.n_rival; ++i) used |= G.rival_pack[i] == k;
      for (int i = 0; i < G.wants.n; ++i) used |= G.wants.order[i] == k; /* (the loading still goes by these: it would read a freed one again) */
      if (G.pack_state[k] <= 0 || used || asked[k - CARDLC_PACK0] == now) continue;
      ++spare;
      if (oldest < 0 || asked[k - CARDLC_PACK0] < asked[oldest - CARDLC_PACK0]) oldest = k;
    }
    if (spare <= CARDLC_SPARE) break;
    if (!paused++) load_pause();
    wpk_free(&G.packs[oldest]);
    pack_set(oldest, 0);
    paint_set(oldest, 0);
  }
  if (paused) load_sync(NULL);
}
#endif

/* Free the other paints of all car models but the chosen car's and those w wants (NULL:
 * none), once more than a few cars have theirs: the car select's cursor goes past many. */
#define PAINTED_MAX 4
static void car_paints_trim(const load_wants *w, int force) {
  unsigned char keep[NPACKS] = { 0 };
  keep[chosen_color()->pack] = 1;
  int rows[RACE_ROWS], n_rival = rival_rows(G.rival, rows);
  for (int i = 0; i < n_rival; ++i) {
    int paint, rival = rival_look(rows[i], &paint);
    if (rival >= 0) keep[rival] = 1;
  }
  for (int i = 0; G.dressed && i < G.n_rival; ++i) keep[G.rival_pack[i]] = 1;
  for (int i = 0; w && i < w->n_paints; ++i) keep[w->paints[i]] = 1;
  int painted = 0, extra = 0;
  for (int k = 0; k < NPACKS; ++k) {
    painted += G.paint_state[k] != 0;
    extra += G.paint_state[k] != 0 && !keep[k];
  }
  if (!extra || (!force && painted <= PAINTED_MAX)) return;
  load_pause();
  for (int k = 0; k < NPACKS; ++k)
    if (G.paint_state[k] != 0 && !keep[k]) {
      if (G.pack_state[k] > 0) wpk_free_paints(&G.packs[k]);
      paint_set(k, 0);
    }
  load_sync(NULL);
}

void app_car_packs_free(void) {
#ifndef FURA_LITE
  for (int k = 0; k < CAR_VERSUS_MAX; ++k) snd_set_own(k, NULL);
  load_pause();
  for (int k = CARDLC_PACK0; k < NPACKS; ++k) {
    if (G.pack_state[k] > 0) wpk_free(&G.packs[k]);
    if (G.pack_state[k]) pack_set(k, 0);
    if (G.paint_state[k]) paint_set(k, 0);
  }
  if (G.race_model >= G.packs + CARDLC_PACK0 && G.race_model < G.packs + NPACKS) G.race_model = &G.fd3s, G.race_pack = 0;
  const load_wants none = { 0 };
  load_sync(&none);
#endif
}

#ifndef FURA_LITE
/* the car packs changed in the DLC Manager: the car select has them once it is left (the page made again at each press took a second with a hundred
 * cars). Only on the way out of it: no car is on show, none is in hand after it */
static void car_packs_watch(void) {
  static unsigned seen;
  if (!seen) seen = 1; /* (the scan as the game started) */
  if (seen == dlc_changes() || !G.in_menu || (G.menu.screen != MENU_EXTRAS && G.menu.screen != MENU_OPTION && G.menu.screen != MENU_START)) return;
  seen = dlc_changes();
  if (!cardlc_changed()) return;
  garage_save();
  app_car_packs_free();
  car_packs_load();
  menu_cars_changed(&G.menu);
  for (int p = 0; p < (int)(sizeof G.local_menu / sizeof G.local_menu[0]); ++p) menu_cars_changed(&G.local_menu[p]);
  menu_garage_reset(&G.menu);
  garage_load();
}
#endif

void app_memory_warning(void) {
  fprintf(stderr, "memory warning: car models of far makers freed\n");
  perf_file();
  if (G.perf) {
    fprintf(G.perf, "memory warning on screen %d (%s), %.0f MB resident\n", G.menu.screen, G.in_menu ? "menus" : "race",
            resident_mb());
    fflush(G.perf);
  }
  G.low_memory = 1;
  car_packs_trim(G.in_menu, G.in_menu ? &G.wants : NULL);
}

/* Spend what is left of this frame's loading time (no loading thread). More on the race's
 * title page, which is there for the loading, in the boot logos, which cannot be skipped
 * for it, and while the car select waits for its cars (it shows them all at once).
 * LOAD_MIN_MS of it at least, so loading always moves on. The driver does much of an
 * upload's work later (a texture's on its first use, the rest when the frame goes to the
 * GPU), so each step waits for it (glFinish) to count it: the steps then stop in time and
 * the menus keep their 60 fps. */
static float load_hz(void);
static void load_step(double frame_start) {
  /* (issue 153: LOAD_MS is a 60 Hz frame's share; menus drawn at a faster screen's rate have shorter frames, and at 120 Hz 12 ms of loading dropped every frame it ran in) */
  double budget = G.load_hurry ? LOAD_PRE_MS : LOAD_MS * 60.0 / load_hz();
  const double l0 = now_ms();
  MPROF.units = 0, MPROF.unit_max = 0, MPROF.slow_kind = "";
  GLint screen_fb = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &screen_fb);
  glBindFramebuffer(GL_FRAMEBUFFER, load_fb(0));
  static double forced_at, step_ms;
#ifndef __SWITCH__
  /* While nothing waits for the loading the menu's own frame is not held for it: no wait once all is in, and none past the loading's time (it took 4 to 17 ms of
   * every frame of the main menu, for good). A GPU that is never through in time still gets a step each quarter second. */
  static int idle;
  if (!G.load_hurry) {
    int late = 0;
    if (idle) idle = !load_unit(&G.wants, 0);
    else late = !render_gpu_wait(fmax(0.0, budget - (l0 - frame_start)));
    MPROF.wait_ms = now_ms() - l0;
    if (late && l0 - forced_at >= 250.0) forced_at = l0, idle = !load_unit(&G.wants, 0), MPROF.units = 1;
    if (idle || late) {
      glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)screen_fb);
      MPROF.load_ms = now_ms() - l0;
      return;
    }
  }
#endif
  glFinish(); /* the menu's own frame */
  double t0 = now_ms(), sent = t0;
  MPROF.wait_ms = t0 - l0;
  int always = 0;
#ifdef __SWITCH__
  if (G.load_hurry) frame_start = t0, budget = LOAD_PAGE_MS;
  always = G.in_menu && G.local_phase == 3; /* (the tuning before a local race: its course gets a step in every frame) */
#endif
  /* LOAD_MIN_MS, so loading always moves on: in a frame with time left, or one already late (a slow GPU's menu frame, which glFinish waited for) once a
   * quarter second, not in every one, while nothing waits for it. And a step is not begun when the slowest of the last few would not fit in what is left:
   * on a laptop's Intel graphics over Direct3D 11 one took 30 to 50 ms, and two or three in a frame made the 100 ms ones (issue 153). */
  double least = LOAD_MIN_MS;
  if (!G.load_hurry && !always && t0 - frame_start >= budget) {
    if (t0 - forced_at < 250.0) least = 0;
    else forced_at = t0;
  }
  for (double t = t0; t - frame_start + (t > t0 ? step_ms : 0) < budget || t - t0 < least; t = now_ms()) {
    if (t > t0 && t - frame_start + step_ms >= budget) break; /* (LOAD_MIN_MS's: one step, not one more after a slow one) */
    if (!load_unit(&G.wants, 0)) {
#ifndef __SWITCH__
      idle = 1;
#endif
      break;
    }
#ifdef __SWITCH__
    if (!G.load_hurry || now_ms() - sent >= LOAD_BATCH_MS) glFinish(), sent = now_ms();
#else
    glFinish();
#endif
    const double u = now_ms() - t;
    step_ms = u > step_ms * 0.98 ? u : step_ms * 0.98; /* (0.9 forgot a texture of 5 ms after a dozen small steps, and the next one ran past the time) */
    MPROF.units++;
    if (u > MPROF.unit_max) MPROF.unit_max = u, MPROF.slow_kind = MPROF.kind;
    if (mprof_on() > 1) fprintf(stderr, "menuprof step: %.2f ms %s (car model %d)\n", u, MPROF.kind, MPROF.pack);
  }
  (void)sent;
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)screen_fb);
  MPROF.load_ms = now_ms() - l0;
}

/* The thread loads between frames: from the end of a menu frame (app_frame_done, after its
 * presentRenderbuffer) till LOAD_WINDOW_MS after the frame's start, the vsync being at 16.7;
 * more when the menus wait for it. Run alongside the frames, its uploads and first draws went
 * to the GPU and the driver in the middle of theirs, and the menus dropped most of their
 * frames while it warmed the course. */
#define LOAD_WINDOW_MS 13.5
#define LOAD_HURRY_MS 16.0
#define LOAD_LATE_MS 2.0 /* after a late frame */
/* the car select's NOW LOADING: the thread's least time after a frame, the menus at 30 fps
 * meanwhile (after a vsync wait in presentRenderbuffer it had 2 ms of each frame: four car
 * models in ten seconds) */
#define LOAD_WAIT_MS 20.0

void app_frame_done(double present_ms) {
  double t = now_ms();
  G.present_ms = present_ms;
  pthread_mutex_lock(&G.load_mx);
  double until = G.frame_start + (G.load_hurry ? LOAD_HURRY_MS : LOAD_WINDOW_MS);
  double least = t + (G.load_wait ? LOAD_WAIT_MS : LOAD_LATE_MS);
  G.load_until = until > least ? until : least;
  pthread_cond_broadcast(&G.load_cv);
  pthread_mutex_unlock(&G.load_mx);
}

void app_loader(void) {
  pthread_mutex_lock(&G.load_mx);
  G.loader_up = 1;
  pthread_mutex_unlock(&G.load_mx);
  for (;;) {
    pthread_mutex_lock(&G.load_mx);
    G.load_busy = 0;
    pthread_cond_broadcast(&G.load_cv); /* load_pause waits for this */
    while (!G.load_run || G.load_idle || now_ms() >= G.load_until) pthread_cond_wait(&G.load_cv, &G.load_mx);
    G.load_busy = 1;
    load_wants w = G.wants;
    pthread_mutex_unlock(&G.load_mx);
    double t0 = now_ms();
    int did = load_unit(&w, 1);
    pthread_mutex_lock(&G.load_mx);
    int away = G.away;
    pthread_mutex_unlock(&G.load_mx);
    if (away) glFinish(); /* the app goes to the background: nothing of the thread's left in flight */
    else glFlush();       /* for the app's context, which may use what it made after a pause */
    pthread_mutex_lock(&G.load_mx);
    G.load_units++;
    G.load_ms += now_ms() - t0;
    if (!did) G.load_idle = 1;
    pthread_mutex_unlock(&G.load_mx);
  }
}

void app_suspend(int away) {
  pthread_mutex_lock(&G.load_mx);
  G.away = away;
  pthread_mutex_unlock(&G.load_mx);
  if (!away) return;
  bench_stop();
  load_pause();
  /* a race comes back under its pause menu (one already open stays the one) */
  if (!G.in_menu && !G.paused) G.hud.pause_pressed++;
  glFinish(); /* none of the app's GL work left in flight in the background */
  if (G.perf) fflush(G.perf);
}

/* ---- the stickers (vinyls): clCarModelData::constructBody blends the car's vinyl onto its
 * paint's page 1 (nsTextureReplace::TextureReplace); here the same, a composite texture made
 * from data/vinyl/<car>.vpk (tools/stage/pack_vinyl.py) the first time a car is drawn with it,
 * the last few kept (the change screen goes back and forth) */
static struct {
  int pack, body, paint, vinyl, cb, used;
  uint32_t tex; /* 0: the car has no such vinyl */
  char page1[48];
} VIN[VINYL_KEEP];
static int vin_clock;

/* the composite of car pack k (CARDB_PACKS) on body 0..3 in paint `paint` with sticker `vinyl`
 * (menu_state.vinyl's: VinylTexture's entry, 0 none), the bonnet (carbon past 1: page1_cb), and
 * the name of the texture it stands in for; 0 if none (or the car is still loading) */
static uint32_t vinyl_tex(int k, int body, int paint, int vinyl, int bonnet, const char **page1, wpk_scene *kit) {
  int cb = bonnet > 1;
  if (vinyl <= 0 || k < 0 || k >= CARDB_NPACKS) return 0;
  body &= 3;
  for (int i = 0; i < VINYL_KEEP; ++i)
    if (VIN[i].used && VIN[i].pack == k && VIN[i].body == body && VIN[i].paint == paint && VIN[i].vinyl == vinyl &&
        VIN[i].cb == cb) {
      VIN[i].used = ++vin_clock;
      *page1 = VIN[i].page1;
      return VIN[i].tex;
    }
  wpk_scene *stock = car_pack(k);
  if (!stock || (stock == &G.fd3s && !same_name("maz_FD3S", CARDB_PACKS[k]))) return 0;
  int slot = 0;
  for (int i = 1; i < VINYL_KEEP; ++i)
    if (VIN[i].used < VIN[slot].used) slot = i;
  if (VIN[slot].tex) glDeleteTextures(1, &VIN[slot].tex);
  memset(&VIN[slot], 0, sizeof VIN[slot]);
  VIN[slot].pack = k, VIN[slot].body = body, VIN[slot].paint = paint, VIN[slot].vinyl = vinyl, VIN[slot].cb = cb;
  VIN[slot].used = ++vin_clock;
  *page1 = VIN[slot].page1;
  char path[1200];
  snprintf(path, sizeof path, "%s/vinyl/%s.vpk", G.data_dir, CARDB_PACKS[k]);
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  unsigned char head[12 + 192 + 32];
  uint32_t n, np;
  if (fread(head, 1, sizeof head, f) != sizeof head || memcmp(head, "VPK1", 4) != 0) {
    fclose(f);
    return 0;
  }
  memcpy(&n, head + 4, 4);
  memcpy(&np, head + 8, 4);
  memcpy(VIN[slot].page1, head + 12 + 48 * body, 47);
  int works = paint >= 0 && paint < 32 ? head[12 + 192 + paint] : 1;
  /* the entry: the vinyl on this body, the works livery's of the paint's WorksIndex, the
   * carbon bonnet's if it has one */
  unsigned char e[12], best[12];
  int found = 0;
  for (uint32_t i = 0; i < n && fread(e, 1, 12, f) == 12; ++i) {
    if (e[0] != body || e[1] != vinyl || (e[2] && e[2] != works)) continue;
    if (e[3] == cb || !found) memcpy(best, e, 12), found = 1 + (e[3] == cb);
  }
  uint32_t plane, off_size[2];
  uLongf want = 0;
  unsigned char *z = NULL, *px = NULL;
  if (found) {
    memcpy(&plane, best + 8, 4);
    want = (uLongf)512 * 512 * (best[7] ? 1 : 4);
    if (plane < np && fseek(f, (long)(sizeof head + 12 * n + 8 * plane), SEEK_SET) == 0 && fread(off_size, 4, 2, f) == 2 &&
        (z = malloc(off_size[1])) && (px = malloc(want)) && fseek(f, (long)off_size[0], SEEK_SET) == 0 &&
        fread(z, 1, off_size[1], f) == off_size[1]) {
      uLongf got = want;
      if (uncompress(px, &got, z, off_size[1]) != Z_OK || got != want) found = 0;
    } else {
      found = 0;
    }
  }
  fclose(f);
  free(z);
  if (found) {
    char name[64];
    int idx = -1;
    /* the page under the vinyl: a kit with a page of its own (the Gemballa 3.8RS's A: its body A01 has another layout than the stock body 01
     * of the same name) is the one of the kit's pack, else the stock pack's */
    wpk_scene *base = stock;
    if (paint > 0) {
      snprintf(name, sizeof name, "p%d:%s", paint, VIN[slot].page1);
      if (kit && wpk_texture_own(kit, wpk_find_texture(kit, name))) base = kit;
      idx = wpk_find_texture(base, name);
    }
    if (idx < 0 && kit && wpk_texture_own(kit, wpk_find_texture(kit, VIN[slot].page1))) base = kit;
    if (idx < 0) idx = wpk_find_texture(base, VIN[slot].page1);
    double t0 = now_ms();
    VIN[slot].tex = wpk_texture_over(base, idx, px, 512, 512, best[7] ? best + 4 : NULL);
    fprintf(stderr, "vinyl %d on %s body %d paint %d: %s, %.1f ms\n", vinyl, CARDB_PACKS[k], body, paint,
            VIN[slot].tex ? "made" : "failed", now_ms() - t0);
  }
  free(px);
  return VIN[slot].tex;
}

/* s (the car's stock or aero scene) drawn with composite `tex` for its texture page1: the
 * index swapped, its GL name before in *old (vinyl_off puts it back) */
static int vinyl_on(wpk_scene *s, uint32_t tex, const char *page1, uint32_t *old) {
  int i = tex && s ? wpk_find_texture(s, page1) : -1;
  if (i >= 0) *old = s->textures[i], s->textures[i] = tex;
  return i;
}
static void vinyl_off(wpk_scene *s, int i, uint32_t old) {
  if (i >= 0) s->textures[i] = old;
}

/* the car select's 3D cars, with the arcade's menu camera */
static void eye_in(const mat4 *m, const float *p, float *out);

#define AURA_DIR (-1.0f) /* the sign the veins run up the rings (v up the column) */
/* ---- the player's liveries (livery.c): the page of a car's body with its paint, sticker and livery in one stands in for it while the car is drawn.
 * It is made before the frame (livery_sync, livery_race), as that paints in a framebuffer of its own; the draw only finds it. ---- */
int app_livery_kit(int pack, int aero) { return aero == 1 && pack >= 0 && pack < CARDB_NPACKS && !strcmp(CARDB_PACKS[pack], "gem_964_38RS"); }
const char *app_livery_car(int pack) {
#ifndef FURA_LITE
  if (pack >= CARDLC_PACK0 && pack < CARDLC_PACK0 + CARDLC_COUNT) return cardlc_livery(pack - CARDLC_PACK0);
#endif
  return pack >= 0 && pack < CARDB_NPACKS ? CARDB_PACKS[pack] : NULL;
}
static int livery_on(wpk_scene *s, int pack, int aero, int paint, int vinyl, int slot, int small, int make, uint32_t *old) {
  const char *car = app_livery_car(pack);
  if (slot <= 0 || !s || !car) return -1;
  if (app_livery_kit(pack, aero)) return -1;
  const int i = wpk_body_page(s);
  if (i < 0) return -1;
  const int what = paint | vinyl << 8 | aero << 16 | pack << 20;
  const uint32_t tex = make ? liv_make(car, slot, s->textures[i], what, small) : liv_find(car, slot, s->textures[i], what, small);
  if (!tex) return -1;
  *old = s->textures[i], s->textures[i] = tex;
  return i;
}
static void livery_make(int pack, int aero, int paint, int vinyl, int bonnet, int slot, int small) {
  wpk_scene *s = car_pack(pack), *kit = aero ? (G.in_menu || G.local_phase ? menu_aero(pack, aero) : &G.aero) : NULL;
  if (slot <= 0 || !s) return;
  wpk_paint(s, paint);
  if (kit) s = kit, wpk_paint(kit, paint), wpk_share_sync(kit);
  if (pack_no_bodyparts(pack)) vinyl = bonnet = 0;
  const char *page1 = "";
  uint32_t vold = 0, old = 0;
  const uint32_t vt = vinyl_tex(pack, aero, paint, vinyl, bonnet, &page1, kit);
  const int vi = vinyl_on(s, vt, page1, &vold), li = livery_on(s, pack, aero, paint, vinyl, slot, small, 1, &old);
  vinyl_off(s, li, old);
  vinyl_off(s, vi, vold);
}
static int livery_small(const menu_scene *s, int i) { return s->cars[i].cp == 1; } /* (the garage's tiles, the MODS list's) */
static void livery_sync(const menu_scene *s) {
  liv_frame();
  if (!s || !scene_ready(s)) return;
  for (int i = 0; i < s->n; ++i) {
    const menu_car *c = &s->cars[i];
    livery_make(c->pack, c->aero, c->paint, c->vinyl, c->bonnet, c->livery, livery_small(s, i));
  }
}
const char *app_car_file(int pack) {
  static char p[1200];
#ifndef FURA_LITE
  if (pack >= CARDLC_PACK0 && pack < CARDLC_PACK0 + CARDLC_COUNT) return cardlc_model(pack - CARDLC_PACK0);
#endif
  snprintf(p, sizeof p, "%s/cars/%s.wpk", G.data_dir, pack >= 0 && pack < CARDB_NPACKS ? CARDB_PACKS[pack] : "");
  return p;
}
float app_car_tall(int pack) {
  const wpk_scene *s = car_pack(pack);
  float top = 0;
  for (uint32_t i = 0; s && i < s->n_chunk; ++i) top = fmaxf(top, s->chunks[i].hi[1]);
  return top;
}
unsigned app_paint_page(int pack, int paint) {
  wpk_scene *s = car_pack(pack);
  const int i = s && app_livery_car(pack) ? wpk_body_page(s) : -1;
  if (i < 0) return 0;
  wpk_paint(s, paint);
  return s->textures[i];
}

static void menu_draw3d(void *ctx) {
  const menu_scene *s = ctx;
  scene_mask_bodyparts(s);
  float aspect = (float)G.fb_w / (float)G.fb_h;
  float fovy = 2.0f * atanf(tanf(s->fov_x * 0.5f) / (4.0f / 3.0f));
  mat4 proj = mat4_perspective(fovy, aspect, 5.0f, 20000.0f);
  const float up[3] = { 0, 1, 0 };
  mat4 view = mat4_look_at(s->eye, s->at, up);
  mat4 vp = mat4_mul(proj, view);
  render_params rp = { .fog_far = 2e6f, .fog_near = 1e6f, .range = { 1e9f, 1e9f, 1e9f } };
  set_car_light(&rp, menu_env_light(s->env), &view);
  /* (the menus' own car.cg and car_blend.cg, the static map alone: render.c MENU) */
  rp.menu = 1;
  for (int k = 0; k < 3; ++k) rp.ambient[k] += render_look_get()->menu_car_ambient;
  if (s->part == 2) { /* (the coins in the air, over the car whatever their place) */
    if (G.coin_ok <= 0 || s->n_coin <= 0) return;
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    render_begin(&rp);
    for (int pass = 0; pass < WPK_PASSES; ++pass) {
      render_blend_pass(pass == WPK_BLEND);
      for (int i = 0; i < s->n_coin; ++i) {
        mat4 model;
        float eye[3];
        memcpy(model.m, s->coin_model[i], sizeof model.m);
        eye_in(&model, s->eye, eye);
        wpk_draw(&G.coin, &vp, &model, eye, pass, &rp);
      }
    }
    render_blend_pass(0);
    return;
  }
  /* all the cars at once, not each as it comes in (load_step hurries them meanwhile) */
  if (!scene_ready(s)) return;
  glDepthMask(GL_TRUE);
  glClear(GL_DEPTH_BUFFER_BIT);
  wpk_scene *scene[MENU_MAX_CARS];
  for (int i = 0; i < s->n; ++i) {
    scene[i] = car_pack(s->cars[i].pack);
    if (scene[i] && s->cars[i].aero) {
      wpk_paint(scene[i], s->cars[i].paint);
      wpk_scene *kit = menu_aero(s->cars[i].pack, s->cars[i].aero);
      if (kit) scene[i] = kit, wpk_paint(kit, s->cars[i].paint), wpk_share_sync(kit); /* (a kit with textures of its own is painted itself) */
      else ((menu_scene *)s)->cars[i].aero = 0; /* (a kit still loading, or none for this car, as a ghost from the server may ask: the stock body, not nothing) */
    }
  }
  /* clSpriteAnimeCPModel's own scene: the eye at (0, 0, 1000) on the origin, the frustum
   * (60 degrees across the 640-wide screen, 5 to 20000) on the axis through its dot */
  const float cp_eye[3] = { 0, 0, 1000.0f }, cp_at[3] = { 0, 0, 0 };
  mat4 cp_view = mat4_look_at(cp_eye, cp_at, up);
  render_begin(&rp);
  for (int pass = 0; pass < WPK_PASSES; ++pass) {
    render_blend_pass(pass == WPK_BLEND);
    if (s->tgfloor && G.tgfloor_ok > 0) { /* (the floor grid, where the model has it: the cars' space) */
      mat4 model = mat4_identity();
      float eye[3];
      eye_in(&model, s->eye, eye);
      rp.mirror = rp.wing = rp.bonnet = rp.wheel_custom = rp.body_y = rp.muffler = rp.rollbar = rp.emblem = rp.glass = rp.cleartail = 0;
      rp.wheels = NULL, rp.wheels_hub = 0;
      wpk_draw(&G.tgfloor, &vp, &model, eye, pass, &rp);
    }
    for (int i = 0; i < s->n; ++i) {
      if (!scene[i]) continue;
      wpk_scene *gull = gull_model(s->cars[i].pack, s->cars[i].aero);
      float doors[2][16];
      rp.doors = NULL;
      if (gull) { /* (the gem car's menu body: on the stock pack's textures, painted with it) */
        wpk_scene *base = car_pack(s->cars[i].pack);
        if (base) wpk_paint(base, s->cars[i].paint);
        wpk_paint(gull, s->cars[i].paint), wpk_share_sync(gull);
        scene[i] = gull;
        static float test = -2; /* (test: MT3DX_GULLTEST=<s> every gem car's doors at that time) */
        if (test < -1) test = getenv("MT3DX_GULLTEST") ? (float)atof(getenv("MT3DX_GULLTEST")) : -1;
        const float t = test >= 0 ? test : s->cars[i].door;
        if (t > 0) gull_doors_at(s->cars[i].pack, s->cars[i].aero, t, doors), rp.doors = (const float (*)[16])doors;
      } else if (!s->cars[i].aero) {
        wpk_paint(scene[i], s->cars[i].paint);
      } else { /* (an aero kit is one scene for every car of its pack: two cars with the same kit, the versus' two 3.8RS flying in, each painted at its own draw,
                * not both in the last one's colour) */
        wpk_scene *base = car_pack(s->cars[i].pack);
        if (base) wpk_paint(base, s->cars[i].paint);
        wpk_paint(scene[i], s->cars[i].paint), wpk_share_sync(scene[i]);
      }
      mat4 model;
      memcpy(model.m, s->cars[i].model, sizeof model.m);
      const float *e = s->eye;
      mat4 cvp = vp;
      if (s->cars[i].cp) {
        float h = tanf(0.52359878f) / 64.0f, x = s->cars[i].cp_x, y = s->cars[i].cp_y;
        float ew = G.edge / 1.6f; /* (a wide screen's sides) */
        cvp = mat4_mul(mat4_frustum((-x - ew) * h, (640.0f + ew - x) * h, (y - 480.0f) * h, y * h, 5.0f, 20000.0f), cp_view);
        e = cp_eye;
      }
      /* the eye in the car's frame (the model matrix a rotation, a scale and a translation) */
      const float *m = model.m;
      float k2 = m[0] * m[0] + m[1] * m[1] + m[2] * m[2];
      float d[3] = { e[0] - m[12], e[1] - m[13], e[2] - m[14] };
      float eye[3] = { (d[0] * m[0] + d[1] * m[1] + d[2] * m[2]) / k2, (d[0] * m[4] + d[1] * m[5] + d[2] * m[6]) / k2,
                       (d[0] * m[8] + d[1] * m[9] + d[2] * m[10]) / k2 };
      rp.mirror = s->cars[i].mirror, rp.wing = s->cars[i].wing, rp.bonnet = s->cars[i].bonnet;
      rp.menu = s->cars[i].driver ? 2 : 1;
      rp.plate = s->cars[i].plate;
      const int nobody = pack_no_bodyparts(s->cars[i].pack);
      if (nobody) rp.mirror = rp.wing = rp.bonnet = 0;
      rp.body_y = rp.muffler = rp.rollbar = rp.emblem = rp.glass = rp.cleartail = 0;
      if (s->cars[i].tuned) {
        int pw, hd;
        if (s->cars[i].tune_set) pw = s->cars[i].tune_pw, hd = s->cars[i].tune_hd;
        else menu_tune(&G.menu, &pw, &hd);
        tuned_parts(s->cars[i].pack, pw, hd, &rp);
      }
      if (s->cars[i].cage_show) rp.rollbar = G.parts_rollcage; /* (the ROLL CAGE COLOR select: the cage whatever the tune) */
      rp.cage = s->cars[i].cage;
      rp.wheel_custom = wheel_on(s->cars[i].wheel);
      rp.wheel_drop = s->cars[i].lift;
      /* the cars flying in: their corners' spin and steer (Battle_anm.igb's) */
      static const float still[4];
      rp.wheels = s->cars[i].turned ? (const float (*)[16])s->cars[i].tyre : NULL;
      rp.wheel_rot = still;
      rp.wheels_hub = s->cars[i].turned;
      const char *page1 = "";
      uint32_t vt = vinyl_tex(s->cars[i].pack, s->cars[i].aero, s->cars[i].paint, nobody ? 0 : s->cars[i].vinyl, nobody ? 0 : s->cars[i].bonnet, &page1,
                              s->cars[i].aero ? scene[i] : NULL), vold = 0;
      int vi = vinyl_on(scene[i], vt, page1, &vold);
      uint32_t lold = 0;
      const int li = livery_on(scene[i], s->cars[i].pack, s->cars[i].aero, s->cars[i].paint, nobody ? 0 : s->cars[i].vinyl, s->cars[i].livery, livery_small(s, i), 0, &lold);
      wpk_draw(scene[i], &cvp, &model, eye, pass, &rp);
      vinyl_off(scene[i], li, lold);
      vinyl_off(scene[i], vi, vold);
      draw_wheels(s->cars[i].wheel, s->cars[i].pack, s->cars[i].aero, &cvp, &model, eye, pass, &rp);
    }
    rp.wheels = NULL;
    rp.wheels_hub = 0;
    rp.doors = NULL;
    if (s->get_wheel && s->get_wheel == G.get_wheel_id && G.get_wheel_ok) {
      mat4 model;
      memcpy(model.m, s->wheel_model, sizeof model.m);
      float eye[3];
      eye_in(&model, s->eye, eye);
      rp.mirror = rp.wing = rp.bonnet = rp.wheel_custom = rp.body_y = rp.muffler = rp.rollbar = rp.emblem = rp.glass = rp.cleartail = 0;
      wpk_draw(&G.get_wheel, &vp, &model, eye, pass, &rp);
    }
  }
  /* the under neons (clMenuCar::setMatrix: clNeon::setPosture with (0, -3.1, 0) under the
   * car's matrix) */
  for (int i = 0; i < s->n; ++i) {
    if (!scene[i] || !s->cars[i].neon) continue;
    mat4 model, nproj = proj, nview = view;
    memcpy(model.m, s->cars[i].model, sizeof model.m);
    for (int j = 0; j < 3; ++j) model.m[12 + j] -= 3.1f * model.m[4 + j];
    if (s->cars[i].cp) {
      float h = tanf(0.52359878f) / 64.0f, x = s->cars[i].cp_x, y = s->cars[i].cp_y;
      float ew = G.edge / 1.6f;
      nproj = mat4_frustum((-x - ew) * h, (640.0f + ew - x) * h, (y - 480.0f) * h, y * h, 5.0f, 20000.0f);
      nview = cp_view;
    }
    lights_draw_neon(&nproj, &nview, model.m, s->cars[i].pack, s->cars[i].aero, s->cars[i].neon, &rp);
  }
  /* the aura (clMenuCar::setAura): the layers 01 .. 0(level + 1) of the colour, added, their veins running up the column at a pace each, the glow
   * behind (a quad facing the camera) */
  if (G.aura.n_batch) {
    for (int i = 0; i < s->n; ++i) {
      const int col = s->cars[i].aura - 1, lv = s->cars[i].aura_level;
      if (col < 0 || col > 3 || !scene[i]) continue;
      mat4 model, avp = vp;
      memcpy(model.m, s->cars[i].model, sizeof model.m);
      float eye[3];
      eye_in(&model, s->eye, eye);
      const double t = (double)now_ms() * 0.001; /* (a double: a float of the uptime in seconds steps by 60 ms after a day, a choppy scroll) */
      rp.object_visible = G.aura_visible;
      rp.n_objects = 24;
      render_begin(&rp);
      render_blend_pass(1);
      glDepthMask(GL_FALSE);
      for (int l = 0; l <= lv && l < 5; ++l) {
        memset(G.aura_visible, 0, sizeof G.aura_visible);
        G.aura_visible[col * 5 + l] = 1;
        rp.uv_shift[1] = AURA_DIR * (float)fmod(t * (0.35 + 0.1 * (double)l), 1.0); /* (up the column: u runs round the car, v up it) */
        wpk_draw(&G.aura, &avp, &model, eye, WPK_BLEND, &rp);
      }
      rp.uv_shift[1] = 0;
      glDepthMask(GL_TRUE);
      rp.object_visible = NULL;
      rp.n_objects = 0;
    }
  }
  render_blend_pass(0);
}

/* clMiniatureCourse::update, each frame of a course select on one of Tokyo's cards (the
 * others show a picture, mapChange): the map, the roads and the card's marks; on another card
 * the camera and its aim move to the card's in 8 frames, a straight line ((8 - n) * 0.125 of
 * the way, from where the last card's were); the projection 30 degrees across (Tokyo's maps,
 * "sk"), 5 to 20000; the gradation and the run light (named *graShape, *runlightShape) drawn
 * without the depth test (init's node walk), the gradation's texture running by its
 * sequence, the run light's glow at its sequence's place (the shader turns it to the camera).
 * fade: the screen's, which the arcade lays over in black. */
#define MINI_MOVE 8

static void eye_in(const mat4 *m, const float *p, float *out);

/* the arcade's 60 Hz frames that went by since the miniature was last drawn (1 on a 60 Hz display, 0 or 1 on a 120 Hz one): its camera move and its
 * glow's sequence count these, not draws, or they run twice as fast on a faster display */
static int mini_ticks(void) {
  static double last, acc;
  double now = now_ms();
  if (last == 0.0 || now - last > 250.0) {
    last = now, acc = 0;
    return 1;
  }
  acc += (now - last) * 0.06;
  last = now;
  int n = (int)(acc + 0.15);
  acc -= n;
  return n;
}

static int mini_draw(void *ctx, float fade) {
  const menu_state *m = ctx;
  const int ticks = mini_ticks();
  int ten = m->screen == MENU_TEN_COURSE, vs = m->screen == MENU_VS_AREA, st = m->screen == MENU_ST_RIVAL;
  int card = ten ? m->sel : car_card_course(m->sel); /* (the time attack's: by the card's course, MINI_TA's rows) */
  if (vs) card = m->vs.item;
  if (st) card = menu_story_mini(m);
  if (!G.mini.n_batch || card < 0 || card >= (st ? MINI_ST_CARDS : vs ? MINI_VS_CARDS : ten ? MINI_TEN_CARDS : MINI_TA_CARDS)) return 0;
  const mini_course *mc = st ? &MINI_ST[card] : vs ? &MINI_VS[card] : ten ? &MINI_TEN[card] : &MINI_TA[card];
  if (!mc->on) return 0;
  /* (a data folder from before the story's cards: its pack has fewer objects than the header names; nothing drawn rather than another's) */
  if (mc->map >= G.mini_objects || mc->course >= G.mini_objects || mc->macula >= G.mini_objects || mc->gradation >= G.mini_objects ||
      mc->runlight >= G.mini_objects) return 0;
  if (G.local_phase != 0) {
    G.mini_shown = mc;
    G.mini_move = 0;
  } else if (mc != G.mini_shown) {
    if (G.mini_shown) {
      memcpy(G.mini_from[0], G.mini_shown->eye, sizeof G.mini_from[0]);
      memcpy(G.mini_from[1], G.mini_shown->at, sizeof G.mini_from[1]);
      G.mini_move = MINI_MOVE;
    }
    G.mini_shown = mc;
  }
  float eye[3], at[3];
  float k = 1.0f;
  if (G.mini_move) {
    G.mini_move -= ticks < G.mini_move ? ticks : G.mini_move;
    k = (float)(MINI_MOVE - G.mini_move) * 0.125f;
  }
  for (int i = 0; i < 3; ++i) {
    eye[i] = G.mini_from[0][i] + (mc->eye[i] - G.mini_from[0][i]) * k;
    at[i] = G.mini_from[1][i] + (mc->at[i] - G.mini_from[1][i]) * k;
  }
  float aspect = (float)G.fb_w / (float)G.fb_h;
  float fovy = 2.0f * atanf(tanf(mc->fov * 0.5f) / (4.0f / 3.0f)); /* (the map's own angle across: 30 degrees for Tokyo's and Fukuoka's, 73 for the others', 30 for every map of the story's rival select) */
  mat4 proj = mat4_perspective(fovy, aspect, 5.0f, 20000.0f);
  const float up[3] = { 0, 1, 0 };
  mat4 view = mat4_look_at(eye, at, up);
  mat4 vp = mat4_mul(proj, view);
  mat4 ident = mat4_identity();
  /* the fade as fog: black by 1 - fade wherever it is */
  render_params rp = { .fog_far = 1e7f * fade, .fog_near = 1e7f * fade - 1e7f, .range = { 1e9f, 1e9f, 1e9f },
                       .object_visible = G.mini_visible, .n_objects = MINI_OBJECTS };
  glDepthMask(GL_TRUE);
  glClear(GL_DEPTH_BUFFER_BIT);
  render_begin(&rp);
  memset(G.mini_visible, 0, sizeof G.mini_visible);
  G.mini_visible[mc->map] = G.mini_visible[mc->course] = G.mini_visible[mc->macula] = 1;
  for (int pass = 0; pass < WPK_PASSES; ++pass) {
    render_blend_pass(pass == WPK_BLEND);
    wpk_draw(&G.mini, &vp, &ident, eye, pass, &rp);
  }
  G.mini_frame += ticks;
  /* (the gradation's and the run light's sequences each loop in their own length: 3 s for Tokyo's, 3.5 to 10 s for the other cities') */
  const int fg = G.mini_frame % mc->gframes, fr = G.mini_frame % mc->rframes;
  glDisable(GL_DEPTH_TEST);
  render_blend_pass(1);
  memset(G.mini_visible, 0, sizeof G.mini_visible);
  G.mini_visible[mc->gradation] = 1;
  rp.uv_shift[0] = mc->uv[fg];
  wpk_draw(&G.mini, &vp, &ident, eye, WPK_BLEND, &rp);
  rp.uv_shift[0] = 0;
  G.mini_visible[mc->gradation] = 0;
  G.mini_visible[mc->runlight] = 1;
  /* facing the camera: the view's rows for its axes */
  mat4 bb = ident;
  for (int i = 0; i < 3; ++i) {
    bb.m[i] = view.m[4 * i];
    bb.m[4 + i] = view.m[4 * i + 1];
    bb.m[8 + i] = view.m[4 * i + 2];
    bb.m[12 + i] = mc->run[fr][i];
  }
  float eye_bb[3];
  eye_in(&bb, eye, eye_bb);
  wpk_draw(&G.mini, &vp, &bb, eye_bb, WPK_BLEND, &rp);
  render_blend_pass(0);
  glEnable(GL_DEPTH_TEST);
  return 1;
}

/* frames the race's title page waits for the loading at most (it should never take this
 * long: a way out should something never finish) */
#define PRE_WAIT_MAX (20 * 60)
#define PRE_WAIT_HD (45 * 60) /* (an HD map, read whole before the race: some 15 s on the Mi 6) */
#define HUD_WARM_STEP 4 /* HUD sprites first-drawn a frame on the title page */

/* clRaceThread::initStory: the select's realtime movie before this race (src/storymovie.h), on
 * the race's course, its cars the race's rivals by their ECarType; the race (set up already)
 * starts over once it is done (movie_close) */
#define MOVIE_FADE 20 /* clRaceThread::race's setFade: 1/3 s */
#define EPI_HOLD 10 /* frames the movie after the last race stands at its held end before the result opens (the arcade: TO BE CONTINUED some 1.75 s after the negation, the result its own lead in, issue 108) */
/* a getFade's colour (clFader::draw: 1 atract_p_black, 2 Full_white) as hud_fade's grey */
static float fade_grey(int fade) { return fade == 2 ? 1.0f : 0.0f; }
static void story_cut_start(void);

/* whether a car of this tune shows the tuned exhaust (tuned_parts' muffler) */
static int tuned_muffler(int pack, int power, int handling) {
  render_params t;
  memset(&t, 0, sizeof t);
  tuned_parts(pack, power, handling, &t);
  return t.muffler != 0;
}

/* the cars' sparks and tyre marks for a new race (the marks' tread: about the arcade's tyres') */
#define TYRE_TREAD 2.2f
static void effects_reset(void) {
  spark_reset();
  trail_reset();
  junction_reset();
  for (int k = 0; k < SPARK_CARS; ++k) spark_tyre(k, G.car.tyre_radius[k], TYRE_TREAD);
  /* the backfire's exhausts: the player's car as it is dressed, the rivals' by their pack (a
   * versus' other cars in their own aero) */
  /* (a tuned exhaust is a different set of pipes with fires of their own: the Savanna's is one pipe, not two) */
  int pw, hd;
  menu_tune(&G.menu, &pw, &hd);
  spark_backfire_car(0, G.race_pack, G.menu.aero[G.menu.maker][menu_slot(&G.menu)], tuned_muffler(G.race_pack, pw, hd));
  for (int i = 0; i < CAR_RIVALS; ++i)
    spark_backfire_car(1 + i, i < G.n_rival ? (G.vs_race || G.dressed || G.rival_pack[i] < CARDB_NPACKS ? G.rival_pack[i] : -1) : -1, G.dressed ? G.rival_dress[i].aero : 0,
                       G.dressed && i < G.n_rival ? tuned_muffler(G.rival_pack[i], G.rival_tune[i][0], G.rival_tune[i][1]) : 0);
}

static void movie_open(int select, int race, const int *rows, int n_rows) {
  const storymovie *mv = NULL;
  for (int i = 0; i < STORYMOVIE_N && !mv; ++i)
    if (STORYMOVIE[i].select == select && STORYMOVIE[i].race == race) mv = &STORYMOVIE[i];
  if (!mv || getenv("WMMT_NO_MOVIE")) return;
  car_rival cars[CAR_RIVALS];
  int used[RACE_ROWS] = { 0 };
  memset(cars, 0, sizeof cars);
  for (int k = 0; k < CAR_RIVALS; ++k) {
    G.movie_model[k] = NULL;
    G.movie_pack[k] = -1;
    G.movie_paint[k] = 0;
    cars[k].type = (unsigned)mv->cars[k];
    cars[k].spokes = 5;
    for (int i = 0; mv->cars[k] && i < n_rows && i < G.n_rival; ++i) {
      if (used[i] || RIVALDB[rows[i]].type != mv->cars[k]) continue;
      used[i] = 1;
      cars[k] = G.race_rv[i];
      G.movie_model[k] = G.rival_model[i];
      G.movie_pack[k] = G.rival_pack[i];
      G.movie_paint[k] = G.rival_paint[i];
      break;
    }
    /* No rival of its type: the arcade's model is the select's car in that slot (clEffStoryType::getCar(k), whatever the period's
     * ECarType says), so the race's rival in slot k. Export's episode 81 shows Ishida's car, the Japanese Gemballa (type 3) in its
     * movie's table but the Subaru SVX (type 26) in its race and its model (issue 76): matched by type, no car drove in the movie */
    for (int i = 0; mv->cars[k] && !G.movie_model[k] && i < n_rows && i < G.n_rival; ++i) {
      if (used[i] || RIVALDB[rows[i]].slot != k) continue;
      used[i] = 1;
      cars[k] = G.race_rv[i];
      cars[k].type = (unsigned)mv->cars[k]; /* (the movie's own type for its trails, as the arcade's Init gets it) */
      G.movie_model[k] = G.rival_model[i];
      G.movie_pack[k] = G.rival_pack[i];
      G.movie_paint[k] = G.rival_paint[i];
    }
    /* Nor in that slot: a car only the movie shows (episode 27's Supra, Aizawa's, beside Gachan's Hiace), its type's own model from
     * another select, loaded now */
    for (int j = 0; mv->cars[k] && !G.movie_model[k] && j < RIVALDB_N; ++j) {
      if (RIVALDB[j].type != mv->cars[k]) continue;
      int paint, pack = rival_look(j, &paint);
      if (pack < 0) continue;
      pack_load_now(pack, paint != 0);
      load_sync(NULL); /* (car_pack sees it loaded) */
      G.movie_model[k] = car_pack(pack);
      if (!G.movie_model[k]) continue;
      G.movie_pack[k] = pack;
      G.movie_paint[k] = paint;
      int base_paint, base = rival_base(j, &base_paint);
      for (int t = 0; base >= 0 && t < 6; ++t) cars[k].tyres[t] = CARDB_TYRES[base][t];
      cars[k].spokes = base >= 0 ? (int)CARDB_TYRES[base][6] : 5;
      cars[k].character = RIVALDB[j].character;
      fprintf(stderr, "story movie: car %d (type %d) is %s, not in the race\n", k + 1, mv->cars[k], RIVALDB[j].name);
    }
    if (mv->cars[k] && !G.movie_model[k]) fprintf(stderr, "story movie: car %d (type %d) has no model\n", k + 1, mv->cars[k]);
  }
  car_cutin_stop();
  hud_story_cut_file(NULL);
  float len = car_movie_start(&G.car, mv->movie, &G.race_spec, cars, CAR_RIVALS);
  fprintf(stderr, "story movie %d (select %d race %d): %.0f frames\n", mv->movie, select, race, len);
  if (len <= 1.0f) { /* its trails missing: the race at once */
    car_set_rivals(G.race_rv, G.race_nrv);
    car_start(&G.car, G.race_course, G.menu.manual, &G.race_spec);
    story_cut_start();
    effects_reset();
    return;
  }
  G.movie_len = len;
  G.movie_frame = 0;
  G.movie_fade = mv->fade;
  G.movie_in = 0;
  /* Reset race sound memory so cutscenes never trigger stale countdown/GO or last-second timer ticks (B-398) */
  G.time_shown = 0;
  G.count_shown = 0;
  G.sign = 0;
  G.sign_t = 0;
  car_movie_update(&G.car, 0);
  hud_story_lines(G.menu.story_lines); /* (STORY DIALOGUE: the movie's lines too) */
  hud_demo_start(mv->demo);
}

/* the story's in-race lines (clRaceThread::initStory: Cut::clCutIn::Init with the episode in its
 * loop and the loop) for the race car_start just set up; off in the rest */
static void story_cut_hud_speak(int pos, int row, int anim, int flash_anim, int flash, int x) {
  hud_story_cut_speak(pos, row, anim, flash_anim, flash, x);
}
static void story_cut_start(void) {
  static const car_cutin_cb cb = { story_cut_hud_speak, hud_story_cut_end };
  const char *file = NULL;
  int sel = G.menu.story_sel;
  if (sel >= 0 && G.menu.game == MENU_GAME_STORY && !G.n_ten && !G.vs_race && G.menu.ending != 2) {
    /* (the tuner's story 100..110 in the later loops is the loop's first ten: get_story_index) */
    int n = sel >= 100 ? (sel - 100 > 9 ? 9 : sel - 100) : sel;
    file = car_cutin_start(n, menu_story_loop(&G.menu), &cb);
  } else {
    car_cutin_stop();
  }
  hud_story_cut_file(file);
  hud_story_lines(G.menu.story_lines);
  if (file) fprintf(stderr, "story lines: %s\n", file);
}

/* the movie's end: the race from its start, out of the movie's fade */
static void movie_close(void) {
  car_movie_end();
  hud_demo_end();
  G.movie_len = 0;
  if (G.epilogue == 1) { /* (the movie after the last race: on to its result, the race's end as it was) */
    G.epilogue = 2;
    G.car.race = G.epi_race;
    G.movie_in = 0;
    return;
  }
  car_set_rivals(G.race_rv, G.race_nrv);
  if (car_start(&G.car, G.race_course, G.menu.manual, &G.race_spec) != 0) fprintf(stderr, "race after the movie failed to start\n");
  story_cut_start();
  effects_reset();
  G.movie_in = G.movie_fade ? MOVIE_FADE : 0;
  G.race_frames = 0, G.over_drawn = 0;
  G.time_shown = (int)G.car.race.time_left;
  G.count_shown = 0;
  G.sign = 0;
  G.sign_t = 0;
  G.top_kmh = 0;
}

/* The story's period after the select's last race (clRaceThread::run goes on through clEffStoryType's periods: episode 14's is its TO BE
 * CONTINUED movie, src/storymovie.h's race 1 of select 13): on a WIN, that movie before the result (issue 84). 1 when it started. */
static int rival_rows(int first, int rows[RACE_ROWS]);
static int story_next_race(int select, int race);
static int story_epilogue_start(const car_race *race) {
  const int pick = G.menu.story_pick;
  if (G.epilogue || G.rival < 0 || G.menu.game != MENU_GAME_STORY || G.n_ten || G.vs_race || G.menu.ending == 2) return 0;
  int won = race->won;
  if (getenv("MT3DX_STORY_WIN")) won = getenv("MT3DX_STORY_WIN")[0] != '0';
  if (!won || RIVALDB[G.rival].select != pick || story_next_race(pick, G.story_race) >= 0) return 0;
  int have = 0;
  for (int i = 0; i < STORYMOVIE_N && !have; ++i) have = STORYMOVIE[i].select == pick && STORYMOVIE[i].race == G.story_race + 1;
  if (!have) return 0;
  G.epi_race = *race;
  G.epilogue = 1;
  G.epi_hold = 0;
  int rows[RACE_ROWS];
  const int n = rival_rows(G.rival, rows);
  movie_open(pick, G.story_race + 1, rows, n);
  if (G.movie_len <= 0) { /* (no movie after all: the result at once) */
    G.epilogue = 2;
    G.car.race = G.epi_race;
    return 0;
  }
  /* (the race fades out into it as into a next race: getFade of the race's period) */
  G.period_fade = pick >= 0 && pick < STORYRACE_SELECTS && G.story_race < 5 ? STORYRACE_FADE[pick][G.story_race] : 0;
  G.period_in = G.period_fade ? MOVIE_FADE : 0;
  fprintf(stderr, "story: the movie after select %d's last race\n", pick);
  return 1;
}

/* ---- the versus (the port's: net.c; over a server, tools/vs_server.py; over
 * the LAN, a device hosting with vs_host.c): the lobby while the menus show MENU_VS, then the
 * race the host starts (car_set_versus) on the arcade's own link code. Each player's profile
 * describes its car: maker, car, colour, power, handling (VS_PROFILE_CAR, all an older build
 * sends); then its name's five characters (namedb.h's, 255 past its end) for the lobby to
 * draw in the arcade's own glyphs (VS_PROFILE_NAME); then its title (src/title.h, u16) for the
 * race's boxes (VS_PROFILE_DRESS); then its dress-up (vs_dress_t's, a byte each) for the
 * others to draw it as it is. */
#define VS_PROFILE_CAR 5
#define VS_PROFILE_NAME 10
#define VS_PROFILE_DRESS 12
/* then the build's mark ('W' and VS_BUILD): players on another build (their race code, the
 * physics and its effects can differ) are marked VERSION MISMATCH and hold the start (out of sync); a build from before sends none */
#define VS_PROFILE_BUILD 19
/* The versus's protocol version. Players on another one cannot race together (VERSION MISMATCH, the host's START held), so it changes ONLY when a change
 * makes two machines disagree: what goes over the wire (the lobby, the profile, the statuses and their numbers, the race packet and what it carries), or
 * what both ends must compute alike for a race to stay in sync (the physics and car code the packets feed, the start, the track and ramp choice). A look,
 * a menu, an option, a fix that stays on one machine does not touch it. Bump it by one in the commit that makes such a change, and say why in the log
 * of docs/VERSUS.md "Protocol versions". The static asserts below hold the wire's own numbers: one that fails means the wire changed, so bump this. */
#define VS_BUILD 182
int app_vs_build(void) { return VS_BUILD; }
/* and the car's special colour (menu ccolor: 0 its own) */
#define VS_PROFILE_CC 21
#define VS_PROFILE 22
/* then the soundtrack choice (its sound source (the car's OST) in the top bits, the line + 2 below; 0 none) and the last race's place (0 none): the one who picks the song (the host first, then the last race's winner) is read there */
#define VS_PROFILE_BGM 22
#define VS_PROFILE_PLACE 23
/* and the roll cage's colour (menu cage: 0 the body's; protocol 180's, issue 120) */
#define VS_PROFILE_CAGE 24
/* and the race data's fingerprint (car_data_hash, protocol 181): u32 */
#define VS_PROFILE_DATA 25
/* and this machine's round trip to the host (net.c's PING, once a second; protocol 182): 1 + ms / 10, 0 not known, 255 at most (the lobby's) */
#define VS_PROFILE_PING 29
#define VS_PROFILE_LEN 30
/* and a car pack's car, which the bytes before give as the standard car it drives as: its number (cardlc_id, u32, 0 none) and its colour. A build
 * without them, or a player without the pack, shows the standard car */
#define VS_PROFILE_CUSTOM 30
#define VS_PROFILE_SOURCE 35 /* and the mod's own number behind it (cardlc_source, u64, 0 none: a pack or a game from before it) */
#define VS_PROFILE_SENT 43
_Static_assert(RENDER_CAGE_COLORS == MENU_CAGE_COLORS, "the roll cage's colours: render.h and menu.h");
_Static_assert(CAR_LINK_PACKET == 0x278 && NET_PLAYERS == 4 && VS_PROFILE_LEN == 30 && MENU_VS_TUNED == 76 && MENU_VS_READY == 12 && MENU_VS_PRACTICE == 13 && MENU_VS_DAY_OMAKASE == 72 && MENU_VS_CARDS == 9,
               "the versus's wire changed: bump VS_BUILD (app.c) and note it in docs/VERSUS.md, then update this assert");
#define VS_SILENT 3.0 /* seconds without the server before the screen says so */
#define VS_GONE 10.0  /* seconds without it in a race on: the host is gone */
#define VS_GONE_RACE 5.0 /* ... in a race the packets come 60 times a second: the host is gone when they stop for this long */
#define VS_HANG 30.0 /* seconds a versus race may stand still (loading for the others, the clock not running, nothing heard) before everyone is sent back to try again */
#define VS_CLOSED_NOTICE 180 /* frames of the race's notice of it */
/* the time attack course whose map and HUD a join ramp's race uses (the ramp's road) */
static const signed char VS_RAMP_COURSE[MENU_VS_RAMPS] = { 0, 1, 0, 1, 2, 3, 4, 4, 4, 4, 5, 5, 5, 5, 7, 9, 9, 6, 8, 8, 8, 8 };

/* A hit while racing a versus: the nearest rival, how old its data was and the round trip, to see what the contact was resolved against (the
 * netcode work: docs/VERSUS.md "Measuring"). */
static void vs_contact_log(void) {
  static float pp[3], pv[3], near_min;
  static int have, near_ep, near_k, cool;
  int run = G.vs_race && G.car.race.state == CAR_RACE_RUN && G.car.race.countdown <= 0.0f;
  if (!run) {
    have = near_ep = 0;
    return;
  }
  const float *p = G.car.pos;
  float v[3] = { (p[0] - pp[0]) * 6.0f, (p[1] - pp[1]) * 6.0f, (p[2] - pp[2]) * 6.0f }; /* (the world's unit is 10 cm: car.c's m/s) */
  float dv = sqrtf((v[0] - pv[0]) * (v[0] - pv[0]) + (v[2] - pv[2]) * (v[2] - pv[2])); /* (this frame's change of velocity over the road, m/s: a hit's sudden one, as car.c's cues take it) */
  int had = have;
  memcpy(pp, p, sizeof pp), memcpy(pv, v, sizeof pv), have = 1;
  if (cool > 0) cool--;
  int best = -1;
  float bd = 1e9f;
  for (int i = 0; i < G.n_rival && i < CAR_RIVALS; ++i) {
    if (!G.car.rival_shown[i]) continue;
    const float *m = G.car.rival_body[i];
    float dx = m[12] - p[0], dy = m[13] - p[1], dz = m[14] - p[2], d = 0.1f * sqrtf(dx * dx + dy * dy + dz * dz); /* (metres) */
    if (d < bd) bd = d, best = i;
  }
  if (best < 0) return;
  /* a close pass: the closest it came (within 8 m: the cars are 4.5 m long) */
  if (bd < 8.0f) {
    if (!near_ep || bd < near_min) near_min = bd, near_k = best;
    near_ep = 1;
  } else if (near_ep) {
    near_ep = 0;
    NETLOG("versus near: rival %d (pcb %d) came within %.1f m, its data %d frames old, rtt %.0f ms\n", near_k, G.rival_pcb[near_k], (double)near_min,
            net_age_frames(G.rival_pcb[near_k]), net_rtt_ms());
  }
  /* a hit with a rival close: what its contact was resolved against */
  if (had && dv > 0.5f && bd < 7.0f && !cool) {
    cool = 18;
    car_link_contact();
    NETLOG("versus contact: rival %d (pcb %d) %.1f m away, its data %d frames old, rtt %.0f ms, my speed %.0f km/h, change of velocity %.2f m/s\n", best,
            G.rival_pcb[best], (double)bd, net_age_frames(G.rival_pcb[best]), net_rtt_ms(), (double)(G.car.speed * 3.6f), (double)dv);
  }
}

/* The versus' clocks: each machine's sim runs a step a display refresh, so a CRT at 59.94 Hz falls behind a 60 Hz monitor by 0.1%: 6 frames in a minute,
 * and the races' starts are skewed besides. The host's clock is the race's: a client holds its frame counter to the host's (net_clock_ahead_frames),
 * dropping a step when it is ahead and running one more when behind, quickly while far off (the countdown takes the start's skew out unseen), one
 * in 8 frames when a few frames, none within 1.5 frames. */
static int vs_corr_ahead, vs_corr_behind;
static int vs_pace(int steps) {
  static int since;
  if (!G.vs_race || G.vs_go.pcb == 0 || G.menu.finish) return steps;
  int ok;
  double err = net_clock_ahead_frames(0, &ok);
  if (!ok) return steps;
  since++;
  static int frames;
  if (++frames >= 120) { /* (what it did, every 2 s of a race) */
    NETLOG("versus sync: %.1f frames ahead of the host, %d steps dropped and %d added in the last 2 s\n", err, vs_corr_ahead, vs_corr_behind);
    frames = vs_corr_ahead = vs_corr_behind = 0;
  }
  double a = err < 0 ? -err : err;
  if (a < (G.interp ? 6.0 : 1.5) || since < (a > 6.0 ? 1 : 8)) return steps; /* (smooth motion follows the host by the clock's pace, vs_rate; whole steps only when far off) */
  since = 0;
  if (err > 0 && steps > 0) steps--, vs_corr_ahead++;
  else if (err < 0) steps++, vs_corr_behind++;
  return steps;
}

/* Smooth motion's way to follow the host's clock: this machine's own runs a little fast or slow (up to 3 %, the error over 2.5 s) in place of a step dropped or
 * run twice, which the picture shows as a jump. */
static float vs_rate(void) {
  if (!G.interp || !G.vs_race || G.vs_go.pcb == 0 || G.menu.finish) return 1.0f;
  int ok;
  double err = net_clock_ahead_frames(0, &ok);
  if (!ok) return 1.0f;
  double r = err / 150.0;
  r = r > 0.03 ? 0.03 : r < -0.03 ? -0.03 : r;
  return (float)(1.0 - r);
}

static void vs_link_send(const unsigned char *p, int len, void *ctx) { (void)ctx; net_race_send(p, len); }
static void vs_link_receive(void *ctx) { (void)ctx; net_race_receive(); }

static void vs_profile(unsigned char *p) {
  int power, handling;
  if (getenv("MT3DX_CARPICK")) /* test: the versus in that car too (the race's own pick below comes after the profile has gone out) */
    for (int mk = 0; mk < CARDB_ALL; ++mk)
      for (int ci = 0; ci < CARDB_NCARS[mk]; ++ci)
        if (strstr(CARDB_CARS[mk][ci].label, getenv("MT3DX_CARPICK"))) G.menu.maker = mk, G.menu.car = ci, G.menu.color = 0, mk = CARDB_ALL - 1, ci = 999;
  if (getenv("MT3DX_CARPICK")) { /* (its MT3DX_CARPICK_COLOR and _AERO in the profile too: the cars flying in show them) */
    const char *e;
    if ((e = getenv("MT3DX_CARPICK_COLOR")) && atoi(e) >= 0 && atoi(e) < CARDB_CARS[G.menu.maker][G.menu.car].ncolors) G.menu.color = atoi(e);
    if ((e = getenv("MT3DX_CARPICK_AERO")) && atoi(e) >= 0 && atoi(e) <= 3) G.menu.aero[G.menu.maker][menu_slot(&G.menu)] = atoi(e);
  }
  menu_tune(&G.menu, &power, &handling);
  p[0] = (unsigned char)(G.menu.maker + CARDB_MAKER0), p[1] = (unsigned char)G.menu.car, p[2] = (unsigned char)G.menu.color; /* (the arcade's maker: vs_car) */
  if (cardb_is_custom(G.menu.maker)) {
    int told_mk = G.menu.maker, told_car = G.menu.car;
    cardlc_told(&told_mk, &told_car);
    p[0] = (unsigned char)(told_mk + CARDB_MAKER0), p[1] = (unsigned char)told_car, p[2] = 0;
  } else if (cardb_is_rival(G.menu.maker, G.menu.car)) p[2] = (unsigned char)(G.menu.car == CARDB_BLACKBIRD && CARDB_BLACKBIRD_RS); /* (one colour: which Blackbird it is, vs_blackbird) */
  p[3] = (unsigned char)power, p[4] = (unsigned char)handling;
  for (int i = 0; i < 5; ++i) p[VS_PROFILE_CAR + i] = G.menu.name[i] >= 0 ? (unsigned char)G.menu.name[i] : 255;
  int title = menu_title(&G.menu);
  p[VS_PROFILE_NAME] = (unsigned char)(title & 0xff), p[VS_PROFILE_NAME + 1] = (unsigned char)(title >> 8 & 0xff);
  int mk = G.menu.maker, sl = menu_slot(&G.menu);
  unsigned char *d = p + VS_PROFILE_DRESS;
  d[0] = (unsigned char)G.menu.aero[mk][sl], d[1] = (unsigned char)G.menu.mirror[mk][sl];
  d[2] = (unsigned char)G.menu.wing[mk][sl], d[3] = (unsigned char)G.menu.bonnet[mk][sl];
  d[4] = G.menu.wheel[mk][sl], d[5] = (unsigned char)G.menu.neon[mk][sl], d[6] = G.menu.vinyl[mk][sl];
  p[VS_PROFILE_BUILD] = 'W', p[VS_PROFILE_BUILD + 1] = getenv("MT3DX_VS_BUILD") ? (unsigned char)atoi(getenv("MT3DX_VS_BUILD")) : VS_BUILD; /* (test: as another build) */
  p[VS_PROFILE_CC] = (unsigned char)(G.menu.ccolor[mk][sl] > 0 ? G.menu.ccolor[mk][sl] : 0);
  p[VS_PROFILE_BGM] = (unsigned char)menu_vs_pick(&G.menu);
  p[VS_PROFILE_PLACE] = (unsigned char)(G.menu.vs.last_place > 0 && G.menu.vs.last_place < 255 ? G.menu.vs.last_place : 0);
  p[VS_PROFILE_CAGE] = (unsigned char)(G.menu.cage[mk][sl] > 0 && G.menu.cage[mk][sl] < MENU_CAGE_COLORS ? G.menu.cage[mk][sl] : 0);
  unsigned h = car_data_hash();
  for (int i = 0; i < 4; ++i) p[VS_PROFILE_DATA + i] = (unsigned char)(h >> 8 * i);
  const unsigned pack = cardb_is_custom(G.menu.maker) ? cardlc_id(G.menu.car) : 0;
  for (int i = 0; i < 4; ++i) p[VS_PROFILE_CUSTOM + i] = (unsigned char)(pack >> 8 * i);
  p[VS_PROFILE_CUSTOM + 4] = (unsigned char)(pack ? G.menu.color : 0);
  const unsigned long long source = pack ? cardlc_source(G.menu.car) : 0;
  for (int i = 0; i < 8; ++i) p[VS_PROFILE_SOURCE + i] = (unsigned char)(source >> 8 * i);
  const double rt = net_rtt_ms();
  p[VS_PROFILE_PING] = (unsigned char)(rt < 0 || vs_host_is_open() ? 0 : rt >= 2530 ? 255 : 1 + (int)(rt / 10)); /* (the host's own: none) */
}

/* who picks the race's song: the host the first time, then the last race's winner (a profile's place byte 1); the host again if that one is gone */
static int vs_picker(const net_lobby *l) {
  for (int i = 0; i < l->n && i < NET_PLAYERS; ++i)
    if (l->player[i].profile_len > VS_PROFILE_PLACE && l->player[i].profile[VS_PROFILE_PLACE] == 1) return i;
  return l->host;
}

/* the picker's song as menu_vs_pick has it (its own if it is this machine, or its profile has none) */
static int vs_picker_song(const menu_state *m) {
  const net_lobby *l = net_lobby_now();
  int p = m->vs.picker;
  if (p != l->me && p >= 0 && p < l->n && l->player[p].profile_len > VS_PROFILE_BGM && l->player[p].profile[VS_PROFILE_BGM]) return l->player[p].profile[VS_PROFILE_BGM];
  return menu_vs_pick(m);
}

/* the same race data: the same fingerprint, or a stock one each (a modded car or course does not race stock ones: each machine drives its own car) */
static int vs_same_data(const net_player *pl) {
  if (pl->profile_len < VS_PROFILE_LEN) return 0;
  const unsigned char *d = pl->profile + VS_PROFILE_DATA;
  unsigned theirs = (unsigned)d[0] | (unsigned)d[1] << 8 | (unsigned)d[2] << 16 | (unsigned)d[3] << 24, mine = car_data_hash();
  return theirs == mine || (car_data_stock(theirs) && car_data_stock(mine));
}

static int vs_same_build(const net_player *pl) {
  return pl->profile_len >= VS_PROFILE && pl->profile[VS_PROFILE_BUILD] == 'W' && pl->profile[VS_PROFILE_BUILD + 1] == (getenv("MT3DX_VS_BUILD") ? (unsigned char)atoi(getenv("MT3DX_VS_BUILD")) : VS_BUILD);
}

/* a player's dress-up from its profile (an older build's, or none sent: stock) */
static vs_dress_t vs_dress(const net_player *pl) {
  vs_dress_t v = { 0 };
  if (pl->profile_len < VS_PROFILE || cardb_is_rival((int)pl->profile[0] - CARDB_MAKER0, pl->profile[1])) return v;
  const unsigned char *d = pl->profile + VS_PROFILE_DRESS;
  v.aero = d[0] <= 3 ? d[0] : 0;
  v.mirror = d[1] <= 1 ? d[1] : 0;
  v.wing = d[2] <= 4 ? d[2] : 0;
  v.bonnet = d[3] <= 3 ? d[3] : 0;
  v.wheel = d[4];
  v.neon = d[5] <= 12 ? d[5] : 0;
  v.vinyl = d[6] < 100 ? d[6] : 0;
  v.cage = pl->profile_len > VS_PROFILE_CAGE && pl->profile[VS_PROFILE_CAGE] < MENU_CAGE_COLORS ? pl->profile[VS_PROFILE_CAGE] : 0;
  return v;
}

/* clEffCarType::isR35: the GT-R R35 (its box shows the tune's steps) */
static int vs_r35(int maker, int car) {
  if (maker < 0 || maker >= CARDB_ALL || car < 0 || car >= CARDB_NCARS[maker]) return 0;
  for (const char *s = CARDB_CARS[maker][car].label; *s; ++s)
    if (s[0] == '[' && s[1] == 'R' && s[2] == '3' && s[3] == '5' && s[4] == ']') return 1;
  return 0;
}

/* A player's car from its profile, in this build's CARDB: 1 and *mk, *car, *color set, 0 none this app knows. The profile names the arcade's maker
 * (the port's + CARDB_MAKER0): the Japan build has GEMBALLA in front and the Export build not, so the port's own numbers named another maker on the
 * other build, a car of the wrong make or none (issue 64: a Japan player's car turned into the Export player's own, with its 280 HP). A car this build
 * has no data for (a Japan player's Gemballa, on the Export build) is the Nissan Z33 in its first colour, undressed (*stand_in 1), as the Export
 * build's own story has Shima's car. */
/* the car of a maker this build leaves out that a player drives (CARDB_GONE: the arcade's maker and car, its label, horsepower and ECarType), or NULL */
static const cardb_gone *vs_gone(const net_player *pl) {
  if (pl->profile_len < VS_PROFILE_CAR || (int)pl->profile[0] >= CARDB_MAKER0) return NULL;
  for (int i = 0; i < CARDB_NGONE; ++i)
    if (CARDB_GONE[i].maker == (int)pl->profile[0] && CARDB_GONE[i].car == (int)pl->profile[1]) return &CARDB_GONE[i];
  return NULL;
}

/* a player in a car pack's car: the standard car it drives as there (another than here, if the two packs were made for other ones); NULL any other car */
static const cardb_car *vs_drives(const net_player *pl) {
#ifndef FURA_LITE
  const unsigned char *p = pl->profile, *d = p + VS_PROFILE_CUSTOM;
  const int m = (int)p[0] - CARDB_MAKER0;
  if (pl->profile_len >= VS_PROFILE_CUSTOM + 5 && (d[0] | d[1] | d[2] | d[3]) && m >= 0 && m < CARDB_CUSTOM && p[1] < CARDB_NCARS[m]) return &CARDB_CARS[m][p[1]];
#endif
  (void)pl;
  return NULL;
}

static int vs_car(const net_player *pl, int *mk, int *car, int *color, int *stand_in) {
  const unsigned char *p = pl->profile;
  *stand_in = 0;
  if (pl->profile_len < VS_PROFILE_CAR) return 0;
#ifndef FURA_LITE
  if (vs_drives(pl)) { /* (a car pack's, if this machine has the mod too; the car it drives as is the other player's choice) */
    const unsigned char *d = p + VS_PROFILE_CUSTOM;
    const unsigned pack = (unsigned)d[0] | (unsigned)d[1] << 8 | (unsigned)d[2] << 16 | (unsigned)d[3] << 24;
    unsigned long long source = 0;
    for (int k = 0; k < 8 && pl->profile_len >= VS_PROFILE_SOURCE + 8; ++k) source |= (unsigned long long)p[VS_PROFILE_SOURCE + k] << 8 * k;
    const int i = cardlc_find(pack, source);
    if (i >= 0) {
      *mk = CARDB_CUSTOM, *car = i, *color = d[4] < CARDB_CARS[CARDB_CUSTOM][i].ncolors ? d[4] : 0;
      return 1;
    }
  }
#endif
  int m = (int)p[0] - CARDB_MAKER0;
  if (m < 0) { /* (a maker this build leaves out) */
    static int z33_mk = -1, z33 = -1;
    for (int i = 0; z33 < 0 && i < CARDB_ALL; ++i)
      for (int j = 0; j < CARDB_NCARS[i]; ++j)
        if (strstr(CARDB_CARS[i][j].label, "[Z33]")) z33_mk = i, z33 = j;
    if (z33 < 0) return 0;
    *mk = z33_mk, *car = z33, *color = 0, *stand_in = 1;
    return 1;
  }
  if (cardb_is_rival(m, p[1])) {
    *mk = m, *car = p[1], *color = 0;
    return 1;
  }
  if (m >= CARDB_ALL || p[1] >= CARDB_NCARS[m] || p[2] >= CARDB_CARS[m][p[1]].ncolors) return 0;
  *mk = m, *car = p[1], *color = p[2];
  return 1;
}

/* a player in the Blackbird: 1 the 3.8 RS, 0 the Z33 (its build's: it drives as that one here too, in this build's body), -1 another car */
static int vs_blackbird(const net_player *pl) {
  if (pl->profile_len < VS_PROFILE_CAR || (int)pl->profile[0] - CARDB_MAKER0 != CARDB_HIDDEN || pl->profile[1] != CARDB_BLACKBIRD) return -1;
  return pl->profile[2] == 1;
}

/* a player's car from its profile (NULL: none this app knows) */
static const cardb_color *vs_color(const net_player *pl) {
  const unsigned char *p = pl->profile;
  int mk, car, color, stand_in;
  if (!vs_car(pl, &mk, &car, &color, &stand_in)) return NULL;
  const cardb_car *c = &CARDB_CARS[mk][car];
  int cc = !stand_in && pl->profile_len > VS_PROFILE_CC ? p[VS_PROFILE_CC] : 0;
  if (cc <= 0 || cc > c->ncustom) return &c->colors[color];
  /* the special colour the player's card wears: its swatch, name and paint over its own colour's (a few copies, one a call: the callers use it at once) */
  static cardb_color wear[8];
  static int at;
  cardb_color *w = &wear[at++ & 7];
  *w = c->colors[color];
  w->swatch = c->custom[cc - 1].swatch;
  w->name = c->custom[cc - 1].name;
  w->paint = c->custom[cc - 1].paint;
  w->pack = c->colors[0].pack; /* (the special paints' model, issue 91) */
  return w;
}

/* the save's name as the versus sends it: its characters' (ASCII) or, a save from before
 * the names, PLAYER n as its card shows (nothing asked) */
static void vs_name(char *name, int n) {
  menu_name_ascii(&G.menu, name, n);
  if (!name[0]) snprintf(name, n, "PLAYER %d", G.menu.save_slot >= 1 && G.menu.save_slot <= MENU_SAVES ? G.menu.save_slot : 1);
}

/* the screen's font has ASCII only (a car's name has full-width signs) */
static void vs_ascii(char *out, int n, const char *s) {
  int k = 0;
  for (; s && *s && k < n - 1; ++s) {
    unsigned char c = (unsigned char)*s;
    if (c < 0x80) out[k++] = (char)c;
    else if (c == 0xef && (unsigned char)s[1] == 0xbc && (unsigned char)s[2] == 0x8d) out[k++] = '-', s += 2; /* － */
  }
  out[k] = 0;
}

/* ---- the online services: their switch and the servers to choose from (save_dir/online), each server's check (GET <url>/api/info) ----
 * The file, a line each: "on 0|1", "asked 0|1", "sel N" (1: the first server line; 0 is an older file's built-in server, gone now) and
 * "server <url> <name>". No server is built in: each one is added by address. */
static void online_load(void) {
  menu_state *m = &G.menu;
  const char *ou = getenv("MT3DX_ONLINE_URL");
  m->srv.n = 0, m->srv.sel = 0, m->srv.on = 0, m->srv.asked = 0;
  m->srv.vs = m->srv.gb = m->srv.ta = 1;
  m->srv.off = 0, m->srv.list_s = 30, m->srv.refresh_s = 5, m->srv.lobby_s = 30, m->srv.link_s = 20; /* (until a server says otherwise) */
  memset(m->srv.list, 0, sizeof m->srv.list);
  if (ou && ou[0]) { /* (a test's server, first in the list) */
    snprintf(m->srv.list[0].name, sizeof m->srv.list[0].name, "%s", ou);
    snprintf(m->srv.list[0].url, sizeof m->srv.list[0].url, "%s", ou);
    m->srv.list[0].state = MENU_SRV_CHECK;
    m->srv.n = 1;
  }
  http_set_build(VS_BUILD); /* (sent with every request: a server too new for this game says so, gate_frame) */
  m->srv.has_net = getenv("MT3DX_NO_NET") ? 0 : net_has_network();
  char path[1200], line[200];
  snprintf(path, sizeof path, "%s/online", G.save_dir);
  FILE *f = fopen(path, "r");
  if (f) {
    int sel = 0;
    while (fgets(line, sizeof line, f)) {
      line[strcspn(line, "\r\n")] = 0;
      int v, vm[3];
      if (sscanf(line, "on %d", &v) == 1) m->srv.on = v != 0;
      else if (sscanf(line, "asked %d", &v) == 1) m->srv.asked = v != 0;
      else if (sscanf(line, "modes %d %d %d", &vm[0], &vm[1], &vm[2]) == 3) m->srv.vs = vm[0] != 0, m->srv.gb = vm[1] != 0, m->srv.ta = vm[2] != 0; /* (a build before it leaves the line out: all on) */
      else if (sscanf(line, "sel %d", &v) == 1) sel = v;
      else if (!strncmp(line, "server ", 7) && m->srv.n < MENU_SRV_MAX) {
        char url[72] = { 0 };
        int used = 0;
        if (sscanf(line + 7, "%71s %n", url, &used) < 1 || (strncmp(url, "http://", 7) && strncmp(url, "https://", 8))) continue;
        if (ou && !strcmp(url, ou)) continue;
        const int i = m->srv.n++;
        snprintf(m->srv.list[i].url, sizeof m->srv.list[i].url, "%s", url);
        snprintf(m->srv.list[i].name, sizeof m->srv.list[i].name, "%s", used ? line + 7 + used : url);
        m->srv.list[i].state = MENU_SRV_CHECK;
      }
    }
    fclose(f);
    m->srv.sel = sel >= 1 && sel <= m->srv.n ? sel - 1 : 0;
  }
  if (getenv("MT3DX_ONLINE")) m->srv.on = atoi(getenv("MT3DX_ONLINE")) != 0, m->srv.asked = 1; /* (a test's) */
  if (!m->srv.vs && !m->srv.gb && !m->srv.ta) m->srv.on = 0, m->srv.vs = m->srv.gb = m->srv.ta = 1; /* (none of them: the services off, as the screen makes it) */
  fprintf(stderr, "online: services %s, %d server%s, server %d%s\n", m->srv.on ? "on" : "off", m->srv.n, m->srv.n == 1 ? "" : "s", m->srv.sel + 1,
          m->srv.has_net ? "" : ", no network");
  fprintf(stderr, "online: versus %s, ghost battles %s, time attack %s\n", m->srv.vs ? "on" : "off", m->srv.gb ? "on" : "off", m->srv.ta ? "on" : "off");
}

static void online_save(void) {
  menu_state *m = &G.menu;
  char path[1200], tmp[1210];
  snprintf(path, sizeof path, "%s/online", G.save_dir);
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *f = fopen(tmp, "w");
  if (!f) return;
  fprintf(f, "on %d\nasked %d\nsel %d\nmodes %d %d %d\n", m->srv.on, m->srv.asked, m->srv.sel + 1, m->srv.vs, m->srv.gb, m->srv.ta);
  for (int i = 0; i < m->srv.n; ++i) fprintf(f, "server %s %s\n", m->srv.list[i].url, m->srv.list[i].name);
  const int bad = ferror(f);
  fclose(f);
  if (bad) {
    remove(tmp);
    return;
  }
  remove(path);
  rename(tmp, path);
}

/* a JSON string's value by its key, in a small flat answer (the server's info): 1 found */
static int json_str(const char *j, const char *key, char *out, size_t n) {
  char k[40];
  snprintf(k, sizeof k, "\"%s\"", key);
  const char *p = strstr(j, k);
  if (!p) return 0;
  p += strlen(k);
  while (*p == ' ' || *p == ':') ++p;
  if (*p != '"') return 0;
  ++p;
  size_t i = 0;
  for (; *p && *p != '"' && i + 1 < n; ++p)
    if ((unsigned char)*p >= 0x20 && (unsigned char)*p < 0x7f) out[i++] = *p; /* (plain characters only: the font's) */
  out[i] = 0;
  return *p == '"';
}

/* time attack's online ranking, each frame in the menus and the races: the server in use while the services are on, its answers */
static void ta_online_frame(int racing) {
  menu_state *m = &G.menu;
  tarank_set(MENU_SRV_TA(m) && !MENU_GATED(m, MENU_OFF_TA) && m->srv.sel >= 0 && m->srv.sel < m->srv.n ? m->srv.list[m->srv.sel].url : NULL);
  {
    const tarank_row *tr;
    int tn = 0;
    const int got = tarank_poll(&tr, &tn);
    if (got < 0) m->rank_online = 0;
    else if (got > 0) {
      memset(m->rank_on_n, 0, sizeof m->rank_on_n);
      for (int i = 0; i < tn; ++i) {
        const tarank_row *r = &tr[i];
        const int slot = r->course < CAR_COURSES ? car_course_ta_slot(r->course) : -1;
        if (slot < 0 || slot >= MENU_RANK_COURSES || m->rank_on_n[slot] >= 10) continue;
        int rmk, rcar;
        if (!cardb_from_wire(r->maker, r->car, &rmk, &rcar)) continue;
        menu_rank_row *o = &m->rank_on_row[slot][m->rank_on_n[slot]++];
        memset(o, 0, sizeof *o);
        o->ms = r->ms;
        memcpy(o->name, r->name, sizeof o->name);
        o->maker = (signed char)rmk, o->car = (signed char)rcar;
        o->hp = (short)car_tune_hp(CARDB_CARS[rmk][rcar].hp, r->power);
        o->grade = (signed char)car_tune_grade(r->power, r->handling);
        o->cls = (signed char)(r->cls >= 0 && r->cls <= 46 ? r->cls : 0);
        o->foreign = rmk != r->maker - CARDB_MAKER0; /* (the Z33 standing in: not the car that ran) */
      }
      m->rank_online = 1;
    }
  }
  tarank_place pl;
  if (tarank_placed(&pl) && racing) { /* the run's place on the online board, a notice over the result (the "model ranking": among the cards with a time in this car) */
    static const char *const TH[4] = { "TH", "ST", "ND", "RD" };
#define ORD(n) ((n) % 100 / 10 == 1 || (n) % 10 > 3 ? TH[0] : TH[(n) % 10])
    char s[96];
    if (pl.flagged) snprintf(s, sizeof s, "ONLINE: YOUR TIME WAITS FOR A CHECK");
    else if (pl.car_of > 1)
      snprintf(s, sizeof s, "%s%d%s OF %d ONLINE, %d%s OF %d IN THIS CAR", pl.kept ? "NEW BEST: " : "", pl.rank, ORD(pl.rank), pl.of, pl.car_rank, ORD(pl.car_rank), pl.car_of);
    else snprintf(s, sizeof s, "%s%d%s OF %d ONLINE", pl.kept ? "NEW BEST: " : "", pl.rank, ORD(pl.rank), pl.of);
#undef ORD
    snprintf(G.vs_left_msg, sizeof G.vs_left_msg, "%s", s);
    G.vs_left_t = 1;
    fprintf(stderr, "ta ranking: notice: %s\n", s);
  }
}

static void vs_test_paste(double now);
static void vs_lobby_frame(void);
static void vs_traverse_frame(void);
/* each frame: the switch and the list saved when changed; on the server list, each server checked (a request at a time per server) */
/* the server's gate: its /api/info (at the start, on a change of server, every 2 minutes while it turns the game away) says whether it is switched off
 * (its panic switch) or this game too old for it; so does any answer (http_gate). Either: the online services work as off (local ghosts, local
 * ranking), and the menus show the notice where the player asks for the server */
#define GATE_SLOT 14 /* (http.h's: the server list 0-7, ghosts 9, rankings 10, lobbies 11, punching 12, card crowns 13) */
static void gate_set(int g, int need) {
  menu_state *m = &G.menu;
  if (g == m->srv.gate && need == m->srv.gate_need) return;
  m->srv.gate = g, m->srv.gate_need = need;
  if (!g) m->srv.gate_offline = 0, m->srv.gate_open = 0;
  fprintf(stderr, "online: server %d %s\n", m->srv.sel + 1, g == MENU_GATE_DISABLED ? "is online but disabled (its panic switch)" : g == MENU_GATE_OUTDATED ? "needs a newer game" : "lets this game in");
  if (g == MENU_GATE_OUTDATED) fprintf(stderr, "online: the server takes build %d and up, this is %d\n", need, VS_BUILD);
}
/* the server's own switches for each service (MENU_OFF_*): from its /api/info, or a call answered "off" */
static void off_set(int bits) {
  menu_state *m = &G.menu;
  if (bits == m->srv.off) return;
  if ((m->srv.off & MENU_OFF_GB) && !(bits & MENU_OFF_GB) && !m->srv.gate) m->srv.gate_offline = 0; /* (ghost battles back on: online again) */
  fprintf(stderr, "online: server %d switches: versus %s, ghost battles %s, time attack %s\n", m->srv.sel + 1, bits & MENU_OFF_VS ? "OFF" : "on",
          bits & MENU_OFF_GB ? "OFF" : "on", bits & MENU_OFF_TA ? "OFF" : "on");
  m->srv.off = bits;
}
/* a number in an answer ("key":n), or d */
static int json_int(const char *body, const char *key, int d) {
  char k[32];
  snprintf(k, sizeof k, "\"%s\":", key);
  const char *p = strstr(body, k);
  if (!p) return d;
  p += strlen(k);
  while (*p == ' ') ++p;
  return *p == '-' || (*p >= '0' && *p <= '9') ? atoi(p) : d;
}
/* the pace a server asks for (bounded here as well) */
static void pace_set(const char *body) {
  menu_state *m = &G.menu;
  const int l = json_int(body, "list_s", m->srv.list_s), r = json_int(body, "refresh_s", m->srv.refresh_s), k = json_int(body, "link_s", m->srv.link_s),
            h = json_int(body, "lobby_s", m->srv.lobby_s);
  const int L = l <= 0 ? 0 : l < 10 ? 10 : l > 600 ? 600 : l, R = r < 2 ? 2 : r > 120 ? 120 : r, K = k < 10 ? 10 : k > 600 ? 600 : k, H = h < 20 ? 20 : h > 80 ? 80 : h;
  if (L != m->srv.list_s || R != m->srv.refresh_s || K != m->srv.link_s || H != m->srv.lobby_s)
    fprintf(stderr, "online: the server's pace: browser %d s (0: REFRESH only), REFRESH gap %d s, listing %d s, ghost race check %d s\n", L, R, H, K);
  m->srv.list_s = L, m->srv.refresh_s = R, m->srv.link_s = K, m->srv.lobby_s = H;
}
static void gate_frame(void) {
  menu_state *m = &G.menu;
  static int asked = -1, sel_was = -1;
  static double next;
  int need = 0;
  const int k = http_gate(&need);
  if (k) gate_set(k == HTTP_GATE_DISABLED ? MENU_GATE_DISABLED : MENU_GATE_OUTDATED, need);
  const int o = http_off();
  if (o) off_set(m->srv.off | (o & HTTP_OFF_VS ? MENU_OFF_VS : 0) | (o & HTTP_OFF_GB ? MENU_OFF_GB : 0) | (o & HTTP_OFF_TA ? MENU_OFF_TA : 0));
  { /* a screen that uses the server open while the server turns the game away (the server browser, the ghost battle online): the notice, once a visit */
    static int shown_on = -1;
    const int here = (m->screen == MENU_GHOST && m->gb.online && !m->srv.gate_offline) || (m->screen == MENU_VS && m->vs.browse && m->vs.state == MENU_VS_OFF) ? m->screen : -1;
    const int bit = here == MENU_GHOST ? MENU_OFF_GB : MENU_OFF_VS;
    if (here < 0) shown_on = -1;
    else if (MENU_GATED(m, bit) && !m->srv.gate_open && shown_on != here) {
      shown_on = here;
      m->srv.gate_open = here == MENU_GHOST ? MENU_GATE_ASK_GHOST : MENU_GATE_ASK_RETURN, m->srv.gate_btn = 0, m->srv.gate_why = m->srv.gate ? 0 : bit;
      fprintf(stderr, "online: the server notice (%s%s)\n", here == MENU_GHOST ? "ghost battle" : "server browser", m->srv.gate ? "" : ", switched off");
    }
  }
  const int on = m->srv.on && m->srv.has_net && m->srv.sel >= 0 && m->srv.sel < m->srv.n && m->srv.list[m->srv.sel].url[0];
  if (!on || m->srv.sel != sel_was) {
    if (asked == 1) http_drop(GATE_SLOT);
    asked = -1, sel_was = m->srv.sel, next = 0;
    if (m->srv.gate) gate_set(MENU_GATE_NONE, 0);
    off_set(0);
    if (!on) return;
  }
  const double t = now_ms() * 1e-3;
  if (asked != 1) {
    if (asked == 0 && ((!m->srv.gate && !m->srv.off) || t < next)) return; /* (checked: again every 2 minutes while the server turns the game away, 5 while a service is off) */
    char url[100];
    snprintf(url, sizeof url, "%s/api/info", m->srv.list[m->srv.sel].url);
    if (http_start(GATE_SLOT, url, NULL, NULL, 0) == 0) asked = 1;
    return;
  }
  int st = 0;
  const char *body = NULL;
  const int r = http_poll(GATE_SLOT, &st, &body, NULL);
  if (r == 0) return;
  asked = 0, next = t + 120.0;
  const int ok = r == 1 && st == 200 && body;
  const char *d = ok ? strstr(body, "\"disabled\":") : NULL, *mb = ok ? strstr(body, "\"min_build\":") : NULL;
  const int off = d && !strncmp(d + 11 + (d[11] == ' '), "true", 4), min = mb ? atoi(mb + 12) : 0;
  int bits = 0; /* (each service's switch: "vs":false and so on; an older server says nothing: all on) */
  if (ok) {
    static const char *const KEY[3] = { "\"vs\":", "\"ghosts\":", "\"ta\":" };
    for (int i = 0; i < 3; ++i) {
      const char *p = strstr(body, KEY[i]);
      if (p) {
        p += strlen(KEY[i]);
        while (*p == ' ') ++p;
        if (!strncmp(p, "false", 5)) bits |= 1 << i;
      }
    }
    pace_set(body);
  }
  http_drop(GATE_SLOT); /* (only now: the answer is the request's, freed with it) */
  if (!ok) return; /* (no answer: the services find out themselves) */
  gate_set(off ? MENU_GATE_DISABLED : min > VS_BUILD ? MENU_GATE_OUTDATED : MENU_GATE_NONE, off ? 0 : min);
  off_set(bits);
  if (!m->srv.gate && m->srv.off) next = t + 300.0;
}

static void online_frame(void) {
  menu_state *m = &G.menu;
  { /* the device's network, looked at again every 3 s (a cable or Wi-Fi back: the online rows come back; gone: the services work as off) */
    static double next;
    const double t = now_ms() * 1e-3;
    if (t >= next) {
      next = t + 3.0;
      const int had = m->srv.has_net;
      m->srv.has_net = getenv("MT3DX_NO_NET") ? 0 : net_has_network(); /* (test: as with no network) */
      if (had != m->srv.has_net) fprintf(stderr, "online: %s\n", m->srv.has_net ? "a network is there again" : "no network: the online services wait for one");
    }
  }
  if (m->srv.changed) {
    m->srv.changed = 0;
    online_save();
  }
  vs_test_paste(now_ms() * 1e-3);
  if (getenv("MT3DX_CARDKEY")) { /* test: MT3DX_CARDKEY=<card>: its token made once; the log has the server's id for it (the token's SHA-256), never the token */
    static int done;
    char tok[65], id[65];
    uint8_t h[32];
    if (!done && m->n_own > 0) {
      done = 1;
      if (app_card_token(atoi(getenv("MT3DX_CARDKEY")) % m->n_own, tok)) {
        sha256(tok, 64, h), cardkey_hex(h, 32, id);
        fprintf(stderr, "online: card id on server %d: %.16s\n", m->srv.sel + 1, id);
      }
    }
  }
  { /* ONLINE SERVICES SETTINGS' DELETE MY ONLINE RUNS: the card in use's (its own token: no other card's), on the server in use */
#define DELETE_SLOT 8 /* (http.h's: the server list 0-7) */
    if (m->srv.del_go) {
      m->srv.del_go = 0;
      if (getenv("MT3DX_OWNSEL") && m->own_sel < 0 && m->n_own > 0) m->own_sel = atoi(getenv("MT3DX_OWNSEL")) % m->n_own; /* (test: a card in hand) */
      char tok[65], url[160], auth[80];
      m->srv.del_state = m->own_sel < 0 ? 4 : 3; /* (4: no card in hand) */
      if (m->srv.on && m->srv.has_net && app_card_token(m->own_sel, tok)) {
        snprintf(url, sizeof url, "%s/api/mine/delete", m->srv.list[m->srv.sel].url);
        snprintf(auth, sizeof auth, "Card %s", tok);
        if (http_start_auth(DELETE_SLOT, url, auth, "application/json", "{}", 2) == 0) m->srv.del_state = 1;
      }
      fprintf(stderr, "online: deleting this card's runs on the server%s\n", m->srv.del_state == 1 ? "" : ": not sent (no card, network or client)");
    }
    if (m->srv.del_state == 1) {
      int st = 0;
      const char *body = NULL;
      const int r = http_poll(DELETE_SLOT, &st, &body, NULL);
      if (r != 0) {
        m->srv.del_state = r == 1 && st == 200 ? 2 : 3;
        fprintf(stderr, "online: this card's runs %s (HTTP %d)\n", m->srv.del_state == 2 ? "deleted from the server" : "not deleted", st);
        http_drop(DELETE_SLOT); /* (the ghost battle asks the server again as it opens) */
      }
    }
  }
  gate_frame();
  ta_online_frame(0);
  vs_lobby_frame();
  vs_traverse_frame();
  static int asked_for[MENU_SRV_MAX];
  if (m->screen != MENU_SERVERS) {
    for (int i = 0; i < MENU_SRV_MAX; ++i)
      if (asked_for[i]) http_drop(i), asked_for[i] = 0;
    return;
  }
  for (int i = 0; i < MENU_SRV_MAX; ++i) {
    if (i >= m->srv.n) {
      if (asked_for[i]) http_drop(i), asked_for[i] = 0;
      continue;
    }
    if (m->srv.list[i].state != MENU_SRV_CHECK) continue;
    char url[100];
    snprintf(url, sizeof url, "%s/api/info", m->srv.list[i].url);
    if (!asked_for[i] || http_poll(i, NULL, NULL, NULL) == 2) {
      http_start(i, url, NULL, NULL, 0);
      asked_for[i] = 1;
      continue;
    }
    int st = 0;
    const char *body = NULL;
    const int r = http_poll(i, &st, &body, NULL);
    if (r == 0) continue;
    char game[24] = "", name[40] = "";
    if (r == 1 && st == 200 && json_str(body, "game", game, sizeof game) && !strcmp(game, "super3dx")) {
      m->srv.list[i].state = MENU_SRV_ONLINE;
      if (json_str(body, "name", name, sizeof name) && name[0] && strcmp(name, m->srv.list[i].name)) { /* (the server's own name) */
        snprintf(m->srv.list[i].name, sizeof m->srv.list[i].name, "%s", name);
        m->srv.changed = 1;
      }
    } else
      m->srv.list[i].state = r == 1 ? MENU_SRV_NOT_ONE : MENU_SRV_OFFLINE;
    fprintf(stderr, "online: server %d %s (%s%d)\n", i + 1, m->srv.list[i].state == MENU_SRV_ONLINE ? "online" : r == 1 ? "answers, not a server" : "offline",
            r == 1 ? "HTTP " : "", r == 1 ? st : 0);
    http_drop(i), asked_for[i] = 0; /* (checked again when the screen opens again) */
  }
}

/* the card's token for the server in use (cardkey.h): its key made (and the garage saved) the first time; 0 if no key could be made */
static void garage_save(void);
int app_card_token(int k, char out[65]) {
  menu_state *m = &G.menu;
  if (k < 0 || k >= m->n_own || m->srv.sel < 0 || m->srv.sel >= m->srv.n) return 0;
  menu_own *o = &m->own[k];
  if (!o->has_key) {
    if (!cardkey_random(o->key, 32)) return 0;
    o->has_key = 1;
    garage_save();
    fprintf(stderr, "online: a key made for card %d\n", k);
  }
  cardkey_token(o->key, m->srv.list[m->srv.sel].url, out);
  return 1;
}

/* save_dir/vs_server: the server's address as last entered */
static void vs_ip_load(void) {
  char path[1200];
  snprintf(path, sizeof path, "%s/vs_server", G.save_dir);
  FILE *f = fopen(path, "r");
  if (!f) return;
  char ip[sizeof G.menu.vs.ip] = { 0 };
  if (fgets(ip, sizeof ip, f)) {
    int k = 0;
    for (int i = 0; ip[i]; ++i)
      if (vs_addr_char_ok((unsigned char)ip[i])) ip[k++] = ip[i];
    ip[k] = 0;
    memcpy(G.menu.vs.ip, ip, sizeof ip);
  }
  fclose(f);
}

static void vs_ip_save(void) {
  char path[1200];
  snprintf(path, sizeof path, "%s/vs_server", G.save_dir);
  FILE *f = fopen(path, "w");
  if (!f) return;
  fprintf(f, "%s\n", G.menu.vs.ip);
  fclose(f);
}

/* The NETWORK OPTIONS screen's connection lines (menu.h net_lines) and the diagnostics text for the clipboard: the versus version, this machine's address, the
 * hosting state, the connection and its ping, the last race's lost and late packets. */
/* How the last host / join attempt went (NETWORK OPTIONS shows it: that screen is only reachable outside a game, so "not connected" alone told nothing).
 * Written as the versus code learns it; a change goes to the log too. */
static char vs_last[56];
static void vs_last_set(const char *why) {
  if (!strcmp(vs_last, why)) return;
  snprintf(vs_last, sizeof vs_last, "%s", why);
  fprintf(stderr, "versus: last attempt: %s\n", vs_last);
}

/* (diag: the diagnostics' text, which also says what has not happened yet; the screen leaves those lines out) */
static void net_info_fill(menu_state *m, int diag) {
  const net_lobby *l = net_lobby_now();
  char ip[16] = "", stats[96];
  nat_local_ip(ip);
  const int raced = net_stats_text(stats, sizeof stats);
  snprintf(m->net_lines[0], sizeof m->net_lines[0], "VERSUS VERSION %d (ALL PLAYERS MUST MATCH)", VS_BUILD);
  char shown[24]; /* (this screen is shown and copied for bug reports: a public address is hidden, and the room code is not here at all) */
  log_mask_ip(ip, shown);
  snprintf(m->net_lines[1], sizeof m->net_lines[1], "YOUR ADDRESS: %s", ip[0] ? shown : "UNKNOWN");
  int k = 2; /* (the lines after these two are packed: a line with nothing to say is left out, not shown as "not hosting") */
  {
    char zt_ip[16] = "";
    int zt_up = 0;
    if (ztnx_get_ipv4(NULL, zt_ip, &zt_up) && zt_ip[0])
      snprintf(m->net_lines[k++], sizeof m->net_lines[0], "ZEROTIER: %s (%d DIRECT)", zt_ip, zt_up);
  }
  if (m->vs.hosting && k < 5) snprintf(m->net_lines[k++], sizeof m->net_lines[0], "%s ON UDP PORT %d", m->vs.invite[0] ? "HOSTING ONLINE" : "HOSTING ON THE LAN", vs_host_port());
  if (net_is_open() && l->connected) {
    double rtt = net_rtt_ms();
    if (k < 5) {
      if (rtt >= 0) snprintf(m->net_lines[k++], sizeof m->net_lines[0], "CONNECTED WITH %d PLAYERS. PING TO HOST: %.0f MS", l->n, rtt);
      else snprintf(m->net_lines[k++], sizeof m->net_lines[0], "CONNECTED WITH %d PLAYERS. PING NOT MEASURED YET", l->n);
    }
  } else if (k < 5) {
    if (vs_last[0]) snprintf(m->net_lines[k++], sizeof m->net_lines[0], "LAST ATTEMPT: %s", vs_last);
    else if (diag) snprintf(m->net_lines[k++], sizeof m->net_lines[0], "NO HOST OR JOIN ATTEMPT YET");
  }
  if ((raced || diag) && k < 6) snprintf(m->net_lines[k++], sizeof m->net_lines[0], "%s", stats);
  while (k < 6) m->net_lines[k++][0] = 0; /* (the router's note can name an address: not here) */
}

const char *app_net_diag(void) {
  static char text[1400];
  net_info_fill(&G.menu, 1);
  int n = snprintf(text, sizeof text, "Fura3DXPlus versus diagnostics\n");
  for (int i = 0; i < 6; ++i)
    if (G.menu.net_lines[i][0]) n += snprintf(text + n, sizeof text - (size_t)n, "%s\n", G.menu.net_lines[i]);
  net_info_fill(&G.menu, 0); /* (the screen's own lines back) */
  return text;
}

const char *app_clip_text(void) {
#ifndef FURA_LITE
  if (G.menu.screen == MENU_BENCHMARK) return bench_text;
#endif
  return G.menu.clip;
}
void app_paste(const char *text) { menu_vs_paste(&G.menu, text); }
void app_clipboard_row(int on) { G.menu.clip_ok = on; }
int app_right_click(float x, float y) { return G.in_menu && !G.paused && (menu_viewer_on(&G.menu) || menu_vs_right_click(&G.menu, x, y)); } /* (the car viewer: the right button drags) */
void app_mouse_right(int phase, float x, float y) {
  if (G.in_menu && !G.paused) menu_viewer_mouse(&G.menu, 1, phase, x, y);
}
void app_mouse_wheel(float v, float x, float y) {
  if (G.in_menu && !G.paused) menu_viewer_wheel(&G.menu, v, x, y);
}

/* the screen's pending action for the platform (1 allow through the firewall, 2 open the log folder, 3 diagnostics to the clipboard), once */
int app_net_act(void) {
  int a = G.menu.net_act;
  G.menu.net_act = 0;
  return a;
}

/* everything of the versus off: the client, the host, the LAN's search */
/* the host's hand-off (vs_handoff_frame) */
static struct {
  int mode;       /* this machine the old host: 1 leaving (STOP HOSTING), 2 staying */
  double t0;
  int succ;       /* this machine the next host: 1 its game open, its code not known yet; 2 its code sent */
  double succ_t0, sent_at;
  char sent[NET_MOVE_CODE];
} HO;

static void vs_off(void) {
  if (net_is_open() || vs_host_is_open()) fprintf(stderr, "versus: off (screen %d, state %d)\n", G.menu.screen, G.menu.vs.state);
  net_close();
  vs_host_close();
  nat_close();
  net_scan(0, 0);
  G.menu.vs.hosting = 0;
  G.menu.vs.invite[0] = G.menu.vs.addr[0] = G.menu.vs.natnote[0] = 0;
  G.menu.vs.n_found = 0;
  G.menu.vs.public_game = 0; /* (each game private at first) */
  lobby_unhost();
  punch_unhost();
  G.vs_trav_note[0] = 0;
  memset(&HO, 0, sizeof HO);
}

/* Getting through routers with the online server's help (punch.h), each frame, for an online game with online services on.
 * The host: its socket's public address (STUN) registered under its room code while its lobby has room, the joiners' addresses sent a few packets.
 * A joiner: the host's address asked for (and its own left), tried with the room code's; no answer in RELAY_AFTER s, the relay (TURN) if the
 * server gives one, its address left for the host to send to. Test: MT3DX_RELAY_NOW=1 asks the relay at once and takes no direct answer. */
#define RELAY_AFTER 6.0
static void vs_traverse_frame(void) {
  menu_state *m = &G.menu;
  const int on = MENU_SRV_VS(m) && !MENU_GATED(m, MENU_OFF_VS) && m->srv.sel >= 0 && m->srv.sel < m->srv.n && m->srv.list[m->srv.sel].url[0];
  char tok[65];
  int told_mk = m->maker, told_car = m->car; /* (a car pack's: as its base car) */
  cardlc_told(&told_mk, &told_car);
  if (on && app_card_token(m->own_sel, tok)) punch_server(m->srv.list[m->srv.sel].url, tok, m->name, told_mk + CARDB_MAKER0, told_car);
  else punch_server(NULL, NULL, m->name, told_mk + CARDB_MAKER0, told_car);
  const double now = now_ms() * 1e-3;
  char key[24] = "", sip[16];
  for (int i = 0, k = 0; m->vs.invite[i] && k < 23; ++i)
    if (m->vs.invite[i] != '-') key[k++] = m->vs.invite[i], key[k] = 0; /* (the room code without its dashes: the server's key for the game) */
  /* (test: MT3DX_STUN=ip:port another STUN server, a local one) */
  int stun_port = PUNCH_STUN_PORT;
  char stun_host[64];
  snprintf(stun_host, sizeof stun_host, "%s", getenv("MT3DX_STUN") ? getenv("MT3DX_STUN") : PUNCH_STUN_HOST);
  if (strchr(stun_host, ':')) stun_port = atoi(strchr(stun_host, ':') + 1), *strchr(stun_host, ':') = 0;
  const int stun = on && punch_resolve(stun_host, sip) == 1;
  static struct {
    char key[24];
    double t0;
    int stun_set, join_sent, relay_ok, relay_asked, relay_told, failed, host_stun, host_known;
    double join_again;
    char turn_host[64], user[128], pass[128];
    int turn_port, turn_wait;
  } J;
  punch_answer a;
  const int got = punch_poll(now, &a);
  /* the host */
  if (on && vs_host_is_open() && m->vs.kind == MENU_VS_NET) {
    if (stun && !J.host_stun) vs_host_stun(sip, stun_port), J.host_stun = 1;
    char mip[16];
    int mport = 0;
    static char lan[16]; /* (this machine's LAN address: a joiner in the same house told it, its router may not loop the public one back) */
    static double lan_at = -1e9;
    if (now - lan_at > 30.0) {
      lan_at = now;
      if (nat_local_ip(lan) != 0) lan[0] = 0;
    }
    /* (in the lobby, and through the host's own PRACTICE, where the lobby goes on and the game stays in the server browser: a joiner behind a carrier's NAT,
     * or joining one, gets in only through the server, which forgot the game when it was let go at PRACTICE's start) */
    if (key[0] && (m->vs.state == MENU_VS_LOBBY || m->vs.practice) && m->vs.n < NET_PLAYERS && vs_host_mapped(mip, &mport)) punch_host(key, mip, mport, lan, vs_host_port());
    else punch_unhost();
    char jip[16];
    int jport;
    while (punch_take_joiner(jip, &jport)) vs_host_punch(jip, jport, now);
    return;
  }
  J.host_stun = 0;
  /* a joiner */
  if (!on || !net_is_open() || m->vs.hosting || vs_host_is_open() || m->vs.kind != MENU_VS_NET || !key[0]) { /* (a machine taking the game: its own code now) */
    J.key[0] = 0;
    G.vs_trav_note[0] = 0;
    return;
  }
  if (strcmp(J.key, key)) { /* (a new game asked for) */
    memset(&J, 0, sizeof J);
    snprintf(J.key, sizeof J.key, "%s", key);
    J.t0 = now;
    G.vs_trav_note[0] = 0;
  }
  if (net_heard()) {
    if (G.vs_trav_note[0]) G.vs_trav_note[0] = 0;
    if (!J.relay_told || got != PUNCH_NONE) return;
  }
  if (stun && !J.stun_set) net_stun(sip, stun_port), J.stun_set = 1;
  char mip[16];
  int mport = 0;
  const int mapped = net_mapped(mip, &mport);
  if ((!J.join_sent && (mapped || now - J.t0 > 2.5)) || (J.join_again && now >= J.join_again)) {
    J.join_again = 0;
    punch_join(key, mapped ? mip : "", mport);
    J.join_sent = 1;
  }
  if (got == PUNCH_HOST_ADDR) {
    J.host_known = 1;
    if (!J.relay_asked) net_host_alt(a.ip, a.port), J.relay_ok = a.relay_ok;
    if (!J.relay_asked && a.lan[0]) net_host_lan(a.lan, a.lan_port);
    fprintf(stderr, "versus: the server knows the game%s\n", a.relay_ok ? " (a relay there if needed)" : "");
  } else if (got == PUNCH_NO_HOST && !J.relay_asked) {
    if (now - J.t0 < 20.0) J.join_again = now + 3.0; /* (the host may not be registered yet: asked again a while) */
    else fprintf(stderr, "versus: no help from the server (%s)\n", a.why);
  }
  const int relay_now = getenv("MT3DX_RELAY_NOW") != NULL;
  if (!J.relay_asked && J.relay_ok && !net_heard() && (now - J.t0 > RELAY_AFTER || relay_now)) {
    punch_relay(key);
    J.relay_asked = 1;
    snprintf(G.vs_trav_note, sizeof G.vs_trav_note, "NO DIRECT CONNECTION: TRYING THE RELAY...");
  }
  if (got == PUNCH_RELAY) {
    snprintf(J.turn_host, sizeof J.turn_host, "%s", a.turn_host);
    snprintf(J.user, sizeof J.user, "%s", a.user);
    snprintf(J.pass, sizeof J.pass, "%s", a.pass);
    J.turn_port = a.turn_port, J.turn_wait = 1;
  } else if (got == PUNCH_NO_RELAY) {
    J.failed = 1;
    snprintf(G.vs_trav_note, sizeof G.vs_trav_note, "%s", a.why);
  }
  if (J.turn_wait) {
    char tip[16];
    const int r = punch_resolve(J.turn_host, tip);
    if (r == 1) net_relay(tip, J.turn_port, J.user, J.pass), J.turn_wait = 0;
    else if (r < 0) J.turn_wait = 0, J.failed = 1, snprintf(G.vs_trav_note, sizeof G.vs_trav_note, "THE RELAY CANNOT BE FOUND");
  }
  char rip[16];
  int rport = 0;
  const int rs = net_relay_state(rip, &rport);
  if (rs == 2 && !J.relay_told) { /* the relay up: its address to the host (which sends to it: its router lets the relay's packets in) */
    punch_join(key, rip, rport);
    J.relay_told = 1;
    snprintf(G.vs_trav_note, sizeof G.vs_trav_note, "CONNECTING THROUGH THE RELAY...");
  } else if (rs < 0 && !J.failed) {
    J.failed = 1;
    snprintf(G.vs_trav_note, sizeof G.vs_trav_note, "%s", net_relay_why());
  }
}

/* The server browser (lobby.h), each frame: the list and a game's code to join by for the browser's screen, and a hosted online game listed while
 * its host has it PUBLIC */
static void vs_lobby_frame(void) {
  menu_state *m = &G.menu;
  const int on = MENU_SRV_VS(m) && !MENU_GATED(m, MENU_OFF_VS) && m->srv.sel >= 0 && m->srv.sel < m->srv.n && m->srv.list[m->srv.sel].url[0];
  char tok[65];
  const int keyed = on && app_card_token(m->own_sel, tok);
  int told_mk = m->maker, told_car = m->car; /* (a car pack's: as its base car) */
  cardlc_told(&told_mk, &told_car);
  if (keyed) lobby_server(m->srv.list[m->srv.sel].url, tok, m->name, told_mk + CARDB_MAKER0, told_car);
  else lobby_server(NULL, NULL, m->name, told_mk + CARDB_MAKER0, told_car);
  { /* the list again every srv.list_s while it is up (the server's pace: 0 only on REFRESH), but not once nobody has pressed anything for
     * BROWSE_IDLE s; REFRESH pressed again sooner than srv.refresh_s after the last list asked: asked when that gap is over, once.
     * Test: MT3DX_VSPUBLIC=1 a hosted game PUBLIC, MT3DX_VSAUTO=join in the browser joins its first game */
    enum { BROWSE_IDLE = 180 };
    static double asked = -1e9, input_t;
    static unsigned input_was;
    static int pending;
    const double now = now_ms() * 1e-3;
    if (!input_t || m->input_n != input_was) input_was = m->input_n, input_t = now;
    int pl, pr;
    lobby_pace(&pl, &pr); /* (the last list's own word on the pace: newer than /api/info's) */
    if (pl >= 0) m->srv.list_s = pl <= 0 ? 0 : pl < 10 ? 10 : pl > 600 ? 600 : pl;
    if (pr >= 0) m->srv.refresh_s = pr < 2 ? 2 : pr > 120 ? 120 : pr;
    const double every = m->srv.list_s, gap = m->srv.refresh_s >= 2 ? m->srv.refresh_s : 5;
    const int up = m->screen == MENU_VS && m->vs.browse && m->vs.kind == MENU_VS_NET && !m->vs.hosting && m->vs.state == MENU_VS_OFF;
    if (up && m->vs.browse_state == 1 && every > 0 && now - asked > every && now - input_t < BROWSE_IDLE) m->vs.browse_refresh = 1;
    if (m->vs.browse_refresh && now - asked < gap) m->vs.browse_refresh = 0, pending = 1; /* (too soon after the last: later, once) */
    if (pending && now - asked >= gap) pending = 0, m->vs.browse_refresh = m->vs.browse;
    if (m->vs.browse_refresh) asked = now;
    if (getenv("MT3DX_VSPUBLIC") && m->vs.hosting) m->vs.public_game = 1;
    static int auto_joined;
    if (up && !auto_joined && m->vs.browse_state == 1 && m->vs.browse_n > 0 && getenv("MT3DX_VSAUTO") && !strncmp(getenv("MT3DX_VSAUTO"), "join", 4))
      auto_joined = 1, m->vs.browse_join = 1;
  }
  if (m->vs.browse_refresh) {
    m->vs.browse_refresh = 0;
    if (keyed) lobby_refresh(VS_BUILD), m->vs.browse_state = 0;
    else m->vs.browse_state = 2, snprintf(m->vs.browse_note, sizeof m->vs.browse_note, "%s", !m->srv.on ? "TURN ON ONLINE SERVICES IN SETTINGS FIRST" : !m->srv.vs ? "TURN ON ONLINE VERSUS IN NETWORK OPTIONS FIRST"
                                         : on ? "CHOOSE A CARD FIRST" /* (no card in hand: no key to ask with, so no answer would come) */
                                         : m->srv.gate == MENU_GATE_DISABLED ? "THE SERVER IS DISABLED. TRY AGAIN LATER" : m->srv.gate ? "UPDATE THE GAME TO USE THIS SERVER"
                                         : m->srv.off & MENU_OFF_VS ? "ONLINE VERSUS IS OFF ON THIS SERVER FOR NOW" : "NO SERVER CHOSEN");
  }
  if (m->vs.browse_join) {
    const int k = m->vs.browse_join - 1;
    m->vs.browse_join = 0;
    if (k >= 0 && k < m->vs.browse_n && m->vs.state == MENU_VS_OFF) {
      lobby_join(m->vs.browse_id[k]);
      m->vs.browse_state = 3;
      fprintf(stderr, "lobby: joining %s\n", m->vs.browse_name[k]);
    }
  }
  /* the hosted game: listed while PUBLIC with its room code in */
  if (on && m->vs.public_game && m->vs.hosting && vs_host_is_open() && m->vs.kind == MENU_VS_NET && m->vs.invite[0] && m->vs.state >= MENU_VS_LOBBY) {
    char name[NET_NAME + 1], shown[25]; /* (listed by the host's card name) */
    vs_name(name, sizeof name);
    vs_ascii(shown, sizeof shown, name);
    lobby_host(shown[0] ? shown : "GAME", m->vs.invite, m->vs.n > 0 ? m->vs.n : 1, NET_PLAYERS, m->vs.host_pw[0] != 0, VS_BUILD);
  } else {
    lobby_unhost();
  }
  lobby_row rows[LOBBY_MAX];
  int n = 0;
  char code[24], why[48];
  switch (lobby_poll(rows, &n, code, why)) {
  case LOBBY_LIST:
    m->vs.browse_n = n < MENU_VS_LOBBIES ? n : MENU_VS_LOBBIES;
    if (m->vs.browse_top >= m->vs.browse_n) m->vs.browse_top = m->vs.browse_n > 0 ? (m->vs.browse_n - 1) / MENU_VS_LIST * MENU_VS_LIST : 0; /* (a page start) */
    for (int i = 0; i < m->vs.browse_n; ++i) {
      snprintf(m->vs.browse_id[i], sizeof m->vs.browse_id[i], "%s", rows[i].id);
      snprintf(m->vs.browse_name[i], sizeof m->vs.browse_name[i], "%s", rows[i].name);
      for (char *c = m->vs.browse_name[i]; *c; ++c) *c = *c >= 'a' && *c <= 'z' ? (char)(*c - 32) : *c; /* (the font's capitals) */
      m->vs.browse_pl[i] = (unsigned char)rows[i].players, m->vs.browse_max[i] = (unsigned char)rows[i].max, m->vs.browse_lock[i] = (unsigned char)rows[i].locked;
      m->vs.browse_ping[i] = (short)(rows[i].ping >= 0 && rows[i].ping < 10000 ? rows[i].ping : -1);
    }
    if (m->vs.browse_state != 3) m->vs.browse_state = 1;
    break;
  case LOBBY_CODE:
    if (m->vs.browse && m->vs.state == MENU_VS_OFF) { /* joined as a typed code is, its code and address kept off the screen */
      snprintf(m->vs.ip, sizeof m->vs.ip, "%s", code);
      m->vs.connect = 1;
      m->vs.browse_state = 1;
    }
    break;
  case LOBBY_FAILED:
    m->vs.browse_state = 2;
    snprintf(m->vs.browse_note, sizeof m->vs.browse_note, "%s", why);
    break;
  default: break;
  }
}

/* host a game here: the host on UDP , this app's client on the loopback */
static void vs_host_start(int online) {
  vs_off();
  if (online && G.menu.host_fixed && G.menu.host_room >= 0) online = 2 + G.menu.host_room; /* (NETWORK > HOST PORT FIXED: the same port each time, to forward once; another if it is taken) */
  if (vs_host_open(G.vs_id, online) != 0 || net_open("127.0.0.1", vs_host_port(), G.vs_id) != 0) {
    vs_off();
    snprintf(G.menu.vs.note, sizeof G.menu.vs.note, "COULD NOT START HOSTING: PORT IN USE OR BLOCKED");
    vs_last_set("COULD NOT HOST: NO FREE PORT");
    return;
  }
  G.menu.vs.hosting = 1;
  G.menu.vs.via_browser = 0;
  G.menu.vs.state = MENU_VS_CONNECTING;
  if (!online) {
    char lip[16] = "", zip[16] = "";
    nat_local_ip(lip);
    if (lip[0]) snprintf(G.menu.vs.addr, sizeof G.menu.vs.addr, "LAN: %s : %d", lip, vs_host_port());
    if (ztnx_get_ipv4(NULL, zip, NULL) && zip[0])
      snprintf(G.menu.vs.natnote, sizeof G.menu.vs.natnote, "ZEROTIER: %s : %d", zip, vs_host_port());
  }
  fprintf(stderr, "versus: hosting a game on port %d as %08x\n", vs_host_port(), G.vs_id);
}

/* the games nearby, while nothing is joined: the LAN's answers */
static void vs_search(double now) {
  menu_state *m = &G.menu;
  if (m->vs.kind == MENU_VS_LAN) {
    net_scan(now, 1);
    net_found f[MENU_VS_FOUND];
    m->vs.n_found = net_found_list(f, MENU_VS_FOUND);
    for (int k = 0; k < m->vs.n_found; ++k) {
      char nm[NET_NAME + 1];
      vs_ascii(nm, sizeof nm, f[k].name);
      snprintf(m->vs.found[k], sizeof m->vs.found[k], "%s (%d/%d)", nm, f[k].n, NET_PLAYERS);
    }
  }
}

/* A menu frame's part of the versus: hosting, finding and joining (LAN) or connecting
 * (a server), the lobby as the host has it, the host's START, and the GO that sends this app to
 * the race's loading (its course's map: the race starts once that is in, menu_frame) */
/* The area vote (MENU_VS_AREA, the arcade's seqJoCourseSelect) over the lobby's statuses
 * (menu_vs_status). Each player's card and vote come from its status; this device opens the
 * vote when the host's does. The host counts it (clNet::getJoinArea): once everyone in it has
 * voted, or VS_AREA_LATE s after its own 20 s (a vote not in: the card it was on, omakase's a
 * random area), the most voted card wins, a tie one of them at random; the result shows for
 * VS_REVEAL s, then the race starts on a random start ramp of the area
 * (clEffAreaType::getRandomRamp, the area table 0x97391a0's ramps). */
#define VS_AREA_LATE 3.0
#define VS_REVEAL 1.6
static const signed char AREA_RAMP[8][2] = { { 0, 4 }, { 4, 2 }, { 6, 4 }, { 10, 4 }, { 17, 1 }, { 14, 1 }, { 15, 2 }, { 18, 4 } };

static void vs_day_open(menu_state *m);

static void vs_area(menu_state *m, const net_lobby *l, double now) {
  int host = l->me == l->host;
  if (m->screen == MENU_VS && m->vs.state == MENU_VS_LOBBY && !m->vs.area_go && !host && l->host < m->vs.n) {
    int st = menu_vs_status_plain(l->player[l->host].status, NULL);
    if (st >= MENU_VS_CHOOSING && st < MENU_VS_FINAL && st != MENU_VS_READY && st != MENU_VS_PRACTICE) m->vs.area_go = 1; /* (not a host in PRACTICE) */
  }
  if (m->screen != MENU_VS_AREA) {
    G.vs_area_at = 0;
    return;
  }
  if (!G.vs_area_at) G.vs_area_at = now;
  if (!host) {
    int st = l->host < m->vs.n ? menu_vs_status_plain(l->player[l->host].status, NULL) : 0;
    if (m->vs.area_final < 0 && st >= MENU_VS_FINAL && st < MENU_VS_FINAL + MENU_VS_CARDS) m->vs.area_final = st - MENU_VS_FINAL;
    /* the host on to the time zone vote: this one with it */
    if (MENU_VS_IN_DAY(st)) vs_day_open(m);
    return;
  }
  if (m->vs.area_final < 0) {
    int votes[MENU_VS_CARDS] = { 0 }, all = 1, late = m->vs.timer == 0 && now - G.vs_area_at > 20.0 + VS_AREA_LATE;
    for (int i = 0; i < m->vs.n; ++i) {
      int v = i == m->vs.me ? m->vs.voted : m->vs.other_vote[i];
      int card = i == m->vs.me ? (m->vs.voted ? m->vs.vote : m->vs.item) : m->vs.other[i];
      if (v < 0) continue; /* not in the vote (back from a race late, say) */
      if (v == 2) continue; /* omakase: the others' choice */
      if (!v) {
        all = 0;
        if (!late || card <= 0 || card >= MENU_VS_CARDS) continue;
      }
      if (card > 0 && card < MENU_VS_CARDS) votes[card]++;
    }
    if (!all && !late) return;
    int best = 0, n_best = 0;
    for (int k = 1; k < MENU_VS_CARDS; ++k) best = votes[k] > best ? votes[k] : best;
    int tie[MENU_VS_CARDS];
    for (int k = 1; k < MENU_VS_CARDS; ++k)
      if (votes[k] == best && best) tie[n_best++] = k;
    /* every vote omakase: the arcade's random area */
    m->vs.area_final = n_best ? tie[rand() % n_best] : menu_vs_random_card();
    if (getenv("MT3DX_VSAREA") && atoi(getenv("MT3DX_VSAREA")) > 0 && atoi(getenv("MT3DX_VSAREA")) < MENU_VS_CARDS) m->vs.area_final = atoi(getenv("MT3DX_VSAREA")); /* (test: this card) */
    G.vs_final_at = now;
    fprintf(stderr, "versus: area vote: card %d (%d votes, %d tied)\n", m->vs.area_final, best, n_best);
    return;
  }
  /* the result shown: the start ramp (clEffAreaType::getRandomRamp), the time zone vote */
  if (now - G.vs_final_at >= VS_REVEAL) {
    int a = menu_vs_card_area(m->vs.area_final);
    m->vs.ramp = AREA_RAMP[a < 0 ? 0 : a][0] + rand() % AREA_RAMP[a < 0 ? 0 : a][1];
    vs_day_open(m);
  }
}

/* The time zone vote (MENU_BGM's vs.day, seqJoinDayTimeSelect after seqJoStartRampDecide)
 * over the statuses again: the host counts it (clNet::getJoinDayTime) once everyone in it has
 * voted, or VS_AREA_LATE s after its own 20 s (a vote not in: the card it was on); the most
 * voted zone wins, a tie one at random; the result shows VS_REVEAL s, then the race starts with
 * it (the GO's ramp byte's top bit). The map of the area's city loads under it. */
static void vs_day_open(menu_state *m) {
  int a = menu_vs_card_area(m->vs.area_final);
  if (m->vs.me == m->vs.host) m->course = VS_RAMP_COURSE[m->vs.ramp];
  else if (a >= 0) m->course = VS_RAMP_COURSE[AREA_RAMP[a][0]];
  menu_vs_day_open(m);
}

static void vs_day(menu_state *m, const net_lobby *l, double now) {
  int host = l->me == l->host;
  if (m->screen != MENU_BGM || !m->vs.day) {
    G.vs_day_at = 0;
    return;
  }
  if (!G.vs_day_at) G.vs_day_at = now, G.vs_day_started = 0;
  if (!host) {
    int st = l->host < m->vs.n ? menu_vs_status_plain(l->player[l->host].status, NULL) : 0;
    int zone = st >= MENU_VS_DAY_FINAL && st < MENU_VS_LOADED ? st - MENU_VS_DAY_FINAL : st >= MENU_VS_TUNE && st < MENU_VS_TUNED + 2 ? (st - MENU_VS_TUNE) & 1 : -1;
    if (m->vs.day_final < 0 && zone >= 0) m->vs.day_final = zone, G.vs_day_final_at = now;
    if (m->vs.day_final >= 0 && now - G.vs_day_final_at >= VS_REVEAL) menu_vs_tune_open(m); /* (the result shown, then the HP) */
    return;
  }
  if (m->vs.day_final < 0) {
    int votes[2] = { 0 }, all = 1, late = m->vs.day_timer == 0 && now - G.vs_day_at > 20.0 + VS_AREA_LATE;
    for (int i = 0; i < m->vs.n; ++i) {
      int v = i == m->vs.me ? m->vs.day_voted : m->vs.other_day[i];
      int zone = i == m->vs.me ? m->zone : m->vs.other_zone[i];
      if (v < 0) continue;
      if (v == 2) continue; /* omakase: the others' choice */
      if (!v) {
        all = 0;
        if (!late) continue;
      }
      votes[zone & 1]++;
    }
    if (!all && !late) return;
    m->vs.day_final = m->zones < 2 ? 0 : votes[0] == votes[1] ? rand() % 2 : votes[1] > votes[0];
    /* everyone's race has the host's song (one BGM for all), sent with the GO */
    G.vs_song = vs_picker_song(m);
    G.vs_day_final_at = now;
    fprintf(stderr, "versus: time zone vote: %s (%d morning, %d night)\n", m->vs.day_final ? "night" : "morning", votes[0], votes[1]);
    return;
  }
  /* the result shown, then the HP screen (vs_tune: the START waits for everyone there) */
  if (now - G.vs_day_final_at >= VS_REVEAL) menu_vs_tune_open(m);
}

/* The HP screen (MENU_SETTING with vs.tuning, after the area and the zone are decided: the arcade's power is set per course): everyone sets
 * its HP and presses DONE (its status says so); the host starts the race (START, again each 2 s should it or its GO be lost: the GO moves
 * every screen on) once all are done, or VS_TUNE_LIMIT s after it opened for the ones still choosing. */
#define VS_TUNE_LIMIT 16.0 /* (the screen counts 15 s; a second's grace for the others' clocks) */
static void vs_tune(menu_state *m, const net_lobby *l, double now) {
  if (!m->vs.tuning || m->screen != MENU_SETTING) {
    G.vs_tune_at = 0;
    return;
  }
  if (!G.vs_tune_at) G.vs_tune_at = now, G.vs_day_started = 0;
  if (l->me != l->host) return;
  int all = m->vs.tuned;
  for (int i = 0; i < m->vs.n; ++i)
    if (i != l->me) all &= l->player[i].status >= MENU_VS_TUNED && l->player[i].status < MENU_VS_TUNED + 2;
  if ((all || (!MENU_VS_SOLO(m) && now - G.vs_tune_at > VS_TUNE_LIMIT)) && now - G.vs_day_started >= 2.0) { /* (free drive, PRACTICE: no time limit) */
    G.vs_day_started = now;
    if (m->vs.practice) { /* PRACTICE: its own GO, here (vs_practice_go): untimed, the arcade's traffic */
      G.practice_go = 1, G.practice_ramp = m->vs.ramp | m->vs.day_final << 7 | 1 << 6;
      return;
    }
    net_start(m->vs.ramp | m->vs.day_final << 7 | (m->vs.timer_on && !m->vs.free ? 0 : 1) << 6 | (m->all_out ? 1 : 0) << 5, m->vs.km,
              G.vs_song, m->vs.free ? 0 : (m->vs.traffic_on ? 0 : NET_RULE_NO_TRAFFIC) | m->vs.density << 1); /* (bit 6: the host's TIME LIMIT off, bit 5 its GO ALL OUT; its traffic, free drive's the arcade's) */
  }
}

static int vsaway_done; /* (the MT3DX_VSAWAY test's trip is over) */

/* PRACTICE's race on its way: a GO of its own, this machine alone in it (no packets: vs_practice's race has no link), the longest distance */
static int vs_practice_go(net_go *go) {
  if (!G.practice_go) return 0;
  G.practice_go = 0;
  memset(go, 0, sizeof *go);
  go->seed = net_random32();
  go->ramp = G.practice_ramp;
  go->km = 99;
  go->n = 1, go->pcb = 0;
  go->song = G.vs_song;
  net_player *p = &go->player[0];
  p->id = G.vs_id;
  vs_name(p->name, sizeof p->name);
  vs_profile(p->profile);
  p->profile_len = VS_PROFILE_SENT;
  return 1;
}

/* PRACTICE left for the lobby (the note why), or NULL: the host's, once every other player is READY (it has START to press); a player's, once the host
 * has started (its area vote on: PRACTICE counts as ready for the START) */
static const char *vs_practice_pull(const menu_state *m, const net_lobby *l) {
  if (!m->vs.practice || !l->connected) return NULL;
  if (l->me == l->host) {
    int all = l->n >= 2;
    for (int i = 0; i < l->n; ++i) all &= i == l->me || l->player[i].status == MENU_VS_READY;
    return all ? "EVERYONE IS READY: PRESS START" : NULL;
  }
  if (l->host < 0 || l->host >= l->n) return NULL;
  int st = menu_vs_status_plain(l->player[l->host].status, NULL);
  return st != 0 && st != 1 && st != MENU_VS_READY && st != MENU_VS_PRACTICE ? "THE HOST STARTED THE RACE" : NULL;
}
static void vs_test_paste(double now) {
  menu_state *m = &G.menu;
  if (getenv("MT3DX_VSPASTE") && ((m->screen == MENU_VS && m->vs.state == MENU_VS_OFF) || (m->screen == MENU_SERVERS && m->srv.adding))) { /* test: MT3DX_VSPASTE="<a>|<b>|..": each pasted in turn, a second apart (the join screen's field, or ADD SERVER's) */
    static double at;
    static int k;
    if (!at) at = now;
    if (now - at >= 1.0 * (k + 1)) {
      const char *s = getenv("MT3DX_VSPASTE");
      for (int i = 0; i < k && s; ++i) s = strchr(s, '|') ? strchr(s, '|') + 1 : NULL;
      if (s) {
        char t[80];
        snprintf(t, sizeof t, "%.*s", (int)(strchr(s, '|') ? strchr(s, '|') - s : (long)strlen(s)), s);
        menu_vs_paste(m, t);
        const int sv = m->screen == MENU_SERVERS;
        fprintf(stderr, "test paste [%s]: field [%s] note [%s]\n", t, sv ? m->srv.add : m->vs.ip, sv ? m->srv.note : m->vs.note);
        m->vs.note[0] = m->srv.note[0] = 0;
      }
      ++k;
    }
  }
}

/* ---- The host's hand-off (vs_host.h vs_host_handoff): STOP HOSTING with others in the lobby hands the game to the next player in join order, and
 * the host's MAKE HOST on a player's row (it stays, as a player) to that one. The new host opens its own game with the old one's settings and
 * password, sends its room code (a LAN game: its port) back through the old host, and everyone joins it. ---- */
/* the settings it carries: DISTANCE, the rules (traffic, time limit, go all out, listed), the traffic's density, the password */
static int vs_move_cfg(unsigned char *c) {
  const menu_state *m = &G.menu;
  memset(c, 0, NET_MOVE_CFG);
  c[0] = (unsigned char)m->vs.km;
  c[1] = (unsigned char)((m->vs.traffic_on ? 1 : 0) | (m->vs.timer_on ? 2 : 0) | (m->all_out ? 4 : 0) | (m->vs.public_game ? 8 : 0));
  c[2] = (unsigned char)m->vs.density;
  memcpy(c + 3, m->vs.host_pw, strlen(m->vs.host_pw) < NET_PASS ? strlen(m->vs.host_pw) : NET_PASS);
  return 3 + NET_PASS;
}
static void vs_move_pw(const net_move_t *mv, char pw[NET_PASS + 1]) {
  pw[0] = 0;
  if (mv->cfg_len < 3 + NET_PASS) return;
  int n = 0;
  for (; n < NET_PASS && mv->cfg[3 + n]; ++n) {
    const char c = (char)mv->cfg[3 + n];
    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) break;
    pw[n] = c;
  }
  pw[n] = 0;
}
/* the room code (or "" and the port, a LAN game) of this machine's open game: 1 once known (an online game's needs its router opened or its
 * public address found) */
static int vs_my_code(char code[24], int *port) {
  const menu_state *m = &G.menu;
  *port = vs_host_port();
  code[0] = 0;
  if (!*port) return 0;
  if (m->vs.kind != MENU_VS_NET) return 1; /* (a LAN game: its port, the address the old host sees) */
  int n = 0;
  for (const char *s = m->vs.invite; *s && n < 23; ++s)
    if (*s != '-') code[n++] = *s;
  code[n] = 0;
  /* no code after 8 s (no router opened, no online services): the address the old host sees, this game's port (a router that kept it) */
  return n > 0 || now_ms() * 1e-3 - HO.succ_t0 > 8.0;
}
/* STOP HOSTING (to 0: the next in join order, leaving) or MAKE HOST (to: that player, staying): 1 started */
static int vs_handoff_start(uint32_t to, int leaving) {
  menu_state *m = &G.menu;
  const net_lobby *l = net_lobby_now();
  if (HO.mode || !m->vs.hosting || !vs_host_is_open() || m->vs.state != MENU_VS_LOBBY || m->vs.area_go || m->vs.free || m->vs.practice || l->n < 2) return 0;
  unsigned char cfg[NET_MOVE_CFG];
  const int n = vs_move_cfg(cfg);
  const double now = now_ms() * 1e-3;
  vs_host_handoff(to, cfg, n, now);
  HO.mode = leaving ? 1 : 2, HO.t0 = now;
  snprintf(m->vs.note, sizeof m->vs.note, "HANDING THE GAME TO %s...", to ? "THAT PLAYER" : "THE NEXT PLAYER");
  fprintf(stderr, "versus: handing the game on (%s)\n", leaving ? "stopping hosting" : "staying as a player");
  return 1;
}
/* each frame of the versus' menus, after the lobby's poll: the old host's side, the new host's, everyone's move */
static void vs_handoff_frame(double now) {
  menu_state *m = &G.menu;
  if (HO.mode) { /* the old host: done once everyone has been told for 3 s (leaving: closed), or nobody took it */
    char code[VS_HOST_MOVE_CODE];
    double since = 0;
    const int st = vs_host_handoff_state(code, &since);
    if (st < 0 || st == 0 || (st == 1 && now - HO.t0 > 45.0)) {
      fprintf(stderr, "versus: the hand-off failed (no player took the game)\n");
      if (HO.mode == 1) vs_off(), m->vs.state = MENU_VS_OFF, m->vs.n = 0;
      snprintf(m->vs.note, sizeof m->vs.note, "NO PLAYER COULD TAKE THE GAME");
      HO.mode = 0;
      return;
    }
    if (st == 2 && HO.mode == 1 && now - since > 3.0) {
      fprintf(stderr, "versus: the game is handed on; this machine leaves it\n");
      vs_off();
      m->vs.state = MENU_VS_OFF, m->vs.n = 0;
      snprintf(m->vs.note, sizeof m->vs.note, "THE GAME WAS HANDED TO ANOTHER PLAYER");
      vs_last_set("HANDED THE GAME ON");
      HO.mode = 0;
      return;
    }
  }
  net_move_t mv;
  if (!net_is_open() || !net_move(&mv) || HO.mode == 1) return;
  if (mv.to == G.vs_id && !m->vs.hosting) { /* the next host: its game opened (the old one's settings), its code sent until everyone is told */
    if (!HO.succ) {
      if (mv.cfg_len >= 3 + NET_PASS) {
        if (mv.cfg[0] >= 1 && mv.cfg[0] <= 50) m->vs.km = mv.cfg[0];
        m->vs.traffic_on = mv.cfg[1] & 1, m->vs.timer_on = (mv.cfg[1] >> 1) & 1, m->all_out = (mv.cfg[1] >> 2) & 1;
        if (mv.cfg[2] < CAR_DENSITIES) m->vs.density = mv.cfg[2];
        vs_move_pw(&mv, m->vs.host_pw);
      }
      const int online = m->vs.kind == MENU_VS_NET ? (m->host_fixed && m->host_room >= 0 ? 2 + m->host_room : 1) : 0;
      if (vs_host_open(G.vs_id, online) != 0) {
        fprintf(stderr, "versus: could not open a game to take the host's\n");
        HO.succ = -1;
        return;
      }
      if (online) nat_open(vs_host_port());
      HO.succ = 1, HO.succ_t0 = now, HO.sent_at = 0, HO.sent[0] = 0;
      snprintf(m->vs.note, sizeof m->vs.note, "THE GAME MOVES TO YOUR MACHINE...");
      fprintf(stderr, "versus: taking the game: hosting on port %d\n", vs_host_port());
    }
    if (HO.succ > 0 && !mv.code[0] && now - HO.sent_at >= 0.5 && now - HO.succ_t0 > 0.5) { /* (the router and online services a moment first) */
      char code[24];
      int port = 0;
      if (vs_my_code(code, &port)) {
        net_send_code(port, code);
        HO.sent_at = now;
        if (HO.succ == 1) fprintf(stderr, "versus: this game's code sent to the old host\n");
        HO.succ = 2;
      }
    }
    if (HO.succ > 0 && mv.code[0]) { /* everyone told: this machine's own client to its own game */
      net_close();
      if (net_open("127.0.0.1", vs_host_port(), G.vs_id) != 0) {
        vs_off();
        m->vs.state = MENU_VS_OFF;
        HO.succ = 0;
        return;
      }
      m->vs.hosting = 1, m->vs.via_browser = 0, m->vs.public_game = mv.cfg_len >= 2 && (mv.cfg[1] & 8);
      m->vs.state = MENU_VS_CONNECTING;
      m->vs.note[0] = 0;
      G.vs_asked = now; /* (its own game's answer waited for from now) */
      HO.succ = 0;
      vs_last_set("TOOK OVER HOSTING");
      fprintf(stderr, "versus: hosting the game now (handed on)\n");
    }
    return;
  }
  if (!mv.code[0] || mv.to == G.vs_id) return;
  /* everyone else (and the old host staying, once the others have had 2 s to hear it): to the new game, with its password */
  double since = 0;
  if (HO.mode == 2 && (vs_host_handoff_state(NULL, &since) != 2 || now - since < 2.0)) return;
  char pw[NET_PASS + 1];
  vs_move_pw(&mv, pw);
  char code[NET_MOVE_CODE];
  snprintf(code, sizeof code, "%s", mv.code);
  const int lan = m->vs.kind != MENU_VS_NET;
  const int via = m->vs.via_browser;
  fprintf(stderr, "versus: going to the new host's game\n");
  vs_off();
  HO.mode = 0;
  m->vs.state = MENU_VS_OFF, m->vs.n = 0;
  snprintf(m->vs.pw, sizeof m->vs.pw, "%s", pw);
  m->vs.pw_ask = pw[0] != 0;
  if (lan) { /* "ip:port", as the old host saw the new one */
    char ip[16];
    int port = NET_PORT;
    if (net_room_parse(code, ip, &port) == 0 && net_open(ip, port, G.vs_id) == 0) {
      net_set_password(pw);
      m->vs.state = MENU_VS_CONNECTING;
      G.vs_asked = now;
    }
  } else {
    snprintf(m->vs.ip, sizeof m->vs.ip, "%s", code);
    m->vs.browse = via; /* (a game found in the browser stays out of sight: its code not shown) */
    m->vs.connect = 1;
  }
  vs_last_set("THE GAME MOVED TO ANOTHER HOST");
}

static void vs_menu(void) {
  menu_state *m = &G.menu;
  double now = now_ms() * 1e-3;
  if (m->vs.practice && m->vs.state == MENU_VS_OFF) { /* (its game gone under PRACTICE's screens) */
    char nt[64];
    snprintf(nt, sizeof nt, "%s", m->vs.note[0] ? m->vs.note : "THE GAME CLOSED");
    menu_vs_practice_end(m, nt);
  }
  char name[NET_NAME + 1];
  vs_name(name, sizeof name);
  if (m->vs.away) m->vs.ready = 0; /* (out at the lobby's CHANGE CAR or CUSTOMIZE CAR: the game kept, NOT READY till back) */
  if (m->screen != MENU_VS && m->screen != MENU_VS_AREA && m->screen != MENU_VS_MATCH && m->screen != MENU_VS_STAR && !m->vs.away &&
      !(m->screen == MENU_BGM && m->vs.day) && !(m->screen == MENU_SETTING && m->vs.tuning)) { /* left the screen */
    m->vs.tuning = m->vs.tuned = 0;
    if (net_is_open() || vs_host_is_open() || m->vs.n_found) vs_off();
    m->vs.state = MENU_VS_OFF, m->vs.n = 0;
    return;
  }
  if (m->vs.tuning && m->vs.state == MENU_VS_OFF) { /* (its game gone under the HP screen) */
    menu_vs_tune_close(m);
    return;
  }
  /* test: MT3DX_VSAUTO=host[:n] hosts a LAN game and starts it once n machines (default 2) are in; =join joins the first game found */
  if (getenv("MT3DX_VSAUTO") && m->screen == MENU_VS) {
    const char *a = getenv("MT3DX_VSAUTO");
    static int tick;
    if (++tick > 90 && m->vs.state == MENU_VS_OFF && !m->vs.connect && !m->vs.join && !m->vs.pw_ask) {
      if (!strncmp(a, "host", 4)) m->vs.connect = m->vs.kind == MENU_VS_NET ? 2 : 1; /* (online: HOST GAME) */
      else if (m->vs.kind == MENU_VS_NET && getenv("MT3DX_VSIP")) snprintf(m->vs.ip, sizeof m->vs.ip, "%s", getenv("MT3DX_VSIP")), m->vs.connect = 1; /* (online: this code or address, CONNECT) */
      else if (m->vs.n_found > 0) m->vs.join = 1;
    }
    int mism = 0; /* (as the START button: not with a player who cannot race) */
    for (int i = 0; i < m->vs.n; ++i) mism |= m->vs.mismatch[i];
    if (!strncmp(a, "host", 4) && !mism && m->vs.state == MENU_VS_LOBBY && !m->vs.area_go && m->vs.n >= (a[4] == ':' ? atoi(a + 5) : 2) && tick > (getenv("MT3DX_VSSTART") ? atoi(getenv("MT3DX_VSSTART")) : 400)) m->vs.start = 1; /* (MT3DX_VSSTART: frames first) */ /* (the test players ready themselves, below) */
    if (getenv("MT3DX_VSTAKEN") && m->vs.hosting && !mism && m->vs.state == MENU_VS_LOBBY && !m->vs.area_go && m->vs.n >= atoi(getenv("MT3DX_VSTAKEN"))) { /* (test: a joiner that took the game starts it once n are in, 5 s on) */
      static double in_at;
      if (!in_at) in_at = now;
      if (now - in_at > 5.0) m->vs.start = 1;
    }
    if (!strncmp(a, "join", 4) && m->vs.state == MENU_VS_LOBBY && !getenv("MT3DX_NOREADY") && (!getenv("MT3DX_VSAWAY") || vsaway_done)) m->vs.ready = 1;
  }
  vs_test_paste(now);
  { /* test: MT3DX_VSPASS=<pw> the host's password; MT3DX_VSPW=<pw> typed when a host asks for one (once); MT3DX_VSKICK=<s>: the host kicks place 2 once,
     * that long after it came in */
    static int pass_set, pw_typed, kicked;
    static double two_at;
    if (getenv("MT3DX_VSPASS") && m->vs.hosting && !pass_set) pass_set = 1, snprintf(m->vs.host_pw, sizeof m->vs.host_pw, "%.8s", getenv("MT3DX_VSPASS"));
    if (getenv("MT3DX_VSRULES") && m->vs.hosting && m->vs.state == MENU_VS_LOBBY && !m->vs.rules_open && pass_set < 2) /* (test: GAME SETTINGS opened, on PASSWORD) */
      pass_set = 2, m->vs.rules_open = 1, m->vs.focus = 1 + (int)strtol(getenv("MT3DX_VSRULES"), NULL, 10);
    if (getenv("MT3DX_VSPW") && m->vs.pw_ask && m->vs.state == MENU_VS_OFF && !pw_typed)
      pw_typed = 1, snprintf(m->vs.pw, sizeof m->vs.pw, "%.8s", getenv("MT3DX_VSPW")), m->vs.connect = 1;
    if (getenv("MT3DX_VSKICK") && m->vs.hosting && m->vs.state == MENU_VS_LOBBY && m->vs.n >= 2 && !kicked) {
      if (!two_at) two_at = now;
      if (now - two_at >= atof(getenv("MT3DX_VSKICK"))) kicked = 1, m->vs.kick = 2;
    }
  }
  if (getenv("MT3DX_VSPRACTICE") && m->screen == MENU_VS && m->vs.state == MENU_VS_LOBBY && !m->vs.practice && !m->vs.area_go) { /* test: MT3DX_VSPRACTICE=<s in the lobby>: PRACTICE once */
    static double in_at;
    static int done;
    if (!in_at) in_at = now;
    if (!done && now - in_at >= atof(getenv("MT3DX_VSPRACTICE"))) done = 1, menu_vs_practice(m);
  }
  if (getenv("MT3DX_VSAWAY")) { /* test: MT3DX_VSAWAY=<1 CHANGE CAR | 2 CUSTOMIZE CAR>:<s in the lobby>:<s away>[:<garage car 1..>]: once, from the lobby and back
                                * (MT3DX_VSAUTO=join readies only after it) */
    static double in_at, away_at;
    int done = vsaway_done;
    int kind = 0, pick = 0;
    double at = 0, len = 0;
    sscanf(getenv("MT3DX_VSAWAY"), "%d:%lf:%lf:%d", &kind, &at, &len, &pick);
    if (!done && !m->vs.away && m->vs.state == MENU_VS_LOBBY && m->screen == MENU_VS) {
      if (!in_at) in_at = now;
      if (now - in_at >= at) menu_vs_away(m, kind), away_at = now;
    } else if (!done && m->vs.away && now - away_at >= len) {
      menu_vs_away_done(m, pick);
      vsaway_done = 1;
    }
  }
  if (m->vs.free && m->screen == MENU_VS) { /* FREE DRIVE: this machine's own game, hosted and started at once (the area and time votes are its own) */
    vs_host_solo(1);
    if (m->vs.state == MENU_VS_OFF && !vs_host_is_open() && !m->vs.connect) m->vs.connect = 1;
    if (m->vs.state == MENU_VS_LOBBY && m->vs.me == m->vs.host && !m->vs.area_go) {
      m->vs.km = 99; /* (the longest a GO is taken with, net.c: 99 km) */
      m->vs.area_go = 1;
      fprintf(stderr, "free drive: the area vote\n");
    }
  } else if (!m->vs.free) {
    vs_host_solo(0);
  }
  { /* test: MT3DX_VSHANDOFF=n: the host presses STOP HOSTING 3 s after n players are in its lobby */
    static double full_at;
    const char *ho = getenv("MT3DX_VSHANDOFF");
    if (!ho || !m->vs.hosting || m->vs.state != MENU_VS_LOBBY || m->vs.n < atoi(ho)) full_at = 0;
    else if (!full_at) full_at = now;
    else if (now - full_at > 3.0 && !HO.mode) m->vs.connect = -1, full_at = 1e18, fprintf(stderr, "versus: test: STOP HOSTING\n");
  }
  { /* test: MT3DX_VSMAKEHOST=n: once n players are in its lobby, the host opens the second player's menu (3 s) and presses MAKE HOST (6 s) */
    static double full_at;
    static int step;
    const char *mh = getenv("MT3DX_VSMAKEHOST");
    if (mh && m->vs.hosting && m->vs.state == MENU_VS_LOBBY && m->vs.n >= atoi(mh) && step < 2) {
      if (!full_at) full_at = now;
      if (step == 0 && now - full_at > 3.0) step = 1, m->vs.pmenu = 2, fprintf(stderr, "versus: test: player menu\n");
      if (step == 1 && now - full_at > 6.0) step = 2, m->vs.pmenu = 0, m->vs.make_host = 2, fprintf(stderr, "versus: test: MAKE HOST\n");
    }
  }
  if (m->vs.connect < 0 && !getenv("MT3DX_NO_HANDOFF") && vs_handoff_start(0, 1)) m->vs.connect = 0; /* (STOP HOSTING with others in: the game handed on) */
  if (m->vs.connect) {
    int c = m->vs.connect;
    m->vs.connect = 0;
    m->vs.n = 0;
    m->vs.note[0] = 0;
    G.vs_asked = now;
    if (c < 0) {
      vs_off();
      m->vs.state = MENU_VS_OFF;
    } else if (c == 2) { /* host online: the game here, the router asked to open its port */
      vs_host_start(1);
      if (vs_host_is_open()) nat_open(vs_host_port());
    } else if (m->vs.kind != MENU_VS_NET) {
      vs_host_start(0);
    } else {
      char tip[16];
      int tport = NET_PORT;
      m->vs.via_browser = m->vs.browse; /* (the browser's join: its code is not shown, nor kept as the one typed) */
      if (!m->vs.via_browser) vs_ip_save();
      if (net_room_parse(m->vs.ip, tip, &tport) == 0 && net_open(tip, tport, G.vs_id) == 0) {
        net_set_password(m->vs.pw_ask ? m->vs.pw : ""); /* (a password the host asked for: typed on the join screen) */
        m->vs.state = MENU_VS_CONNECTING;
        { /* the online lobby's ROOM CODE and IP ADDRESS (SHOW): the game's, as typed */
          char code[24];
          net_room_code(tip, tport, code);
          if (strlen(code) == 8) snprintf(m->vs.invite, sizeof m->vs.invite, "%.4s-%.4s", code, code + 4);
          else snprintf(m->vs.invite, sizeof m->vs.invite, "%.5s-%.5s-%.5s", code, code + 5, code + 10);
          snprintf(m->vs.addr, sizeof m->vs.addr, "%s : %d", tip, tport);
          m->vs.show_ip = 0;
        }
        char shown[24];
        log_mask_ip(tip, shown); /* (a server or a friend's public address stays out of the log) */
        fprintf(stderr, "versus: connecting to %s:%d as %08x\n", shown, tport, G.vs_id);
      } else {
        snprintf(m->vs.note, sizeof m->vs.note, "THAT IS NOT A VALID ROOM CODE OR ADDRESS");
        vs_last_set("NOT AN ADDRESS OR ROOM CODE");
      }
    }
  }
  if (m->vs.join) {
    int k = m->vs.join - 1;
    m->vs.join = 0;
    m->vs.note[0] = 0;
    G.vs_asked = now;
    if (m->vs.kind == MENU_VS_LAN) {
      net_found f[MENU_VS_FOUND];
      int n = net_found_list(f, MENU_VS_FOUND);
      if (k < n && net_open(f[k].ip, f[k].port ? f[k].port : NET_PORT, G.vs_id) == 0) {
        net_scan(now, 0);
        m->vs.state = MENU_VS_CONNECTING;
        char shown[24];
        log_mask_ip(f[k].ip, shown);
        fprintf(stderr, "versus: joining %s at %s as %08x\n", f[k].name, shown, G.vs_id);
      }
    }
  }
  if (vs_host_is_open()) {
    /* the host's password (GAME SETTINGS PASSWORD: "*" a new one asked for, made here) and KICK */
    if (m->vs.host_pw[0] == '*') {
      static const char AB[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; /* (no O, 0, I or 1: the font's O and 0 look alike) */
      for (int i = 0; i < 6; ++i) m->vs.host_pw[i] = AB[net_random32() % (sizeof AB - 1)];
      m->vs.host_pw[6] = 0;
      fprintf(stderr, "versus: the game has a password now\n");
    }
    vs_host_password(m->vs.kind == MENU_VS_NET ? m->vs.host_pw : "");
    if (m->vs.kick) {
      const int i = m->vs.kick - 1;
      const net_lobby *kl = net_lobby_now();
      m->vs.kick = 0;
      if (i >= 0 && i < kl->n && i != kl->me) vs_host_kick(kl->player[i].id);
    }
    if (m->vs.make_host) { /* the player menu's MAKE HOST: the game handed to that player, this machine staying in it */
      const int i = m->vs.make_host - 1;
      const net_lobby *kl = net_lobby_now();
      m->vs.make_host = 0;
      if (i >= 0 && i < kl->n && i != kl->me && !vs_handoff_start(kl->player[i].id, 0)) snprintf(m->vs.note, sizeof m->vs.note, "CANNOT HAND THE GAME ON NOW");
    }
  }
  m->vs.kick = 0, m->vs.make_host = 0;
  if (vs_host_is_open()) vs_host_poll(now, name);
  if (vs_host_is_open() && m->vs.kind == MENU_VS_NET) { /* (an online game: the room code, and how the router took it) */
    const nat_info *ni = nat_status();
    char zt_ip[16] = "";
    int has_zt = ztnx_get_ipv4(NULL, zt_ip, NULL) && zt_ip[0];
    snprintf(m->vs.natnote, sizeof m->vs.natnote, "%s", ni->note);
    /* online services on: the game socket's own public address (STUN, vs_traverse_frame) makes the code when the router was not opened, and
     * the server's help gets the players in: no port to forward */
    char mip[16];
    int mport = 0;
    const int helped = MENU_SRV_VS(m) && vs_host_mapped(mip, &mport) && ni->state != NAT_WORKING;
    if (helped && !ni->mapped) snprintf(m->vs.natnote, sizeof m->vs.natnote, "GAME HOSTED. SHARE THE ROOM CODE WITH YOUR FRIENDS");
    if ((ni->state == NAT_READY && ni->ip[0] && !ni->cgnat) || helped) {
      char code[24];
      const char *cip = ni->state == NAT_READY && ni->ip[0] && !ni->cgnat ? ni->ip : mip;
      net_room_code(cip, ni->port ? ni->port : vs_host_port(), code);
      if (strlen(code) == 8) snprintf(m->vs.invite, sizeof m->vs.invite, "%.4s-%.4s", code, code + 4); /* (a letter code) */
      else snprintf(m->vs.invite, sizeof m->vs.invite, "%.5s-%.5s-%.5s", code, code + 5, code + 10);
      snprintf(m->vs.addr, sizeof m->vs.addr, "%s : %d", cip, ni->port ? ni->port : vs_host_port());
      if (has_zt) snprintf(m->vs.natnote, sizeof m->vs.natnote, "ZEROTIER: %s : %d", zt_ip, vs_host_port());
    } else if (has_zt && ni->state == NAT_FAILED) {
      /* Router UPnP unavailable (e.g. CGNAT/hotspot): expose Switch's active zerotier-nx IP + room code! */
      char code[24];
      net_room_code(zt_ip, vs_host_port(), code);
      if (strlen(code) == 8) snprintf(m->vs.invite, sizeof m->vs.invite, "%.4s-%.4s", code, code + 4); /* (a letter code) */
      else snprintf(m->vs.invite, sizeof m->vs.invite, "%.5s-%.5s-%.5s", code, code + 5, code + 10);
      snprintf(m->vs.addr, sizeof m->vs.addr, "%s : %d", zt_ip, vs_host_port());
      snprintf(m->vs.natnote, sizeof m->vs.natnote, "ZEROTIER READY - JOIN WITH IP OR CODE");
    } else {
      m->vs.invite[0] = m->vs.addr[0] = 0;
      if (ni->state == NAT_FAILED && ni->ip[0]) snprintf(m->vs.addr, sizeof m->vs.addr, "%s : %d", ni->ip, ni->port);
    }
  }
  if (m->vs.state == MENU_VS_OFF) vs_search(now);
  if (!net_is_open()) {
    if (m->vs.state != MENU_VS_OFF) m->vs.state = MENU_VS_OFF, m->vs.n = 0;
    return;
  }
  unsigned char profile[VS_PROFILE_SENT];
  vs_profile(profile);
  int st_now = menu_vs_status(m);
  net_poll(now, st_now, name, profile, sizeof profile);
  if (st_now == MENU_VS_LOADED) G.vs_loaded_sent++;
  if (net_refused() && !m->vs.hosting) { /* turned away: the password asked for (again), kicked, or full */
    const int why = net_refused();
    vs_off();
    m->vs.state = MENU_VS_OFF, m->vs.n = 0;
    if (why == NET_REFUSED_PASSWORD) {
      snprintf(m->vs.note, sizeof m->vs.note, "%s", m->vs.pw_ask && m->vs.pw[0] ? "WRONG PASSWORD" : "TYPE THE GAME'S PASSWORD, THEN CONNECT");
      if (!m->vs.pw_ask) m->vs.pw[0] = 0;
      m->vs.pw_ask = 1, m->vs.pw_caret = m->vs.pw_sel_a = -1;
      m->vs.focus = 0;
    } else {
      m->vs.pw_ask = 0, m->vs.pw[0] = 0;
      snprintf(m->vs.note, sizeof m->vs.note, "%s", why == NET_REFUSED_KICKED ? "THE HOST REMOVED YOU FROM THIS GAME" : "THAT GAME IS FULL");
    }
    vs_last_set(why == NET_REFUSED_PASSWORD ? "THE GAME HAS A PASSWORD" : why == NET_REFUSED_KICKED ? "REMOVED BY THE HOST" : "THE GAME WAS FULL");
    fprintf(stderr, "versus: turned away by the host (%s)\n", why == NET_REFUSED_PASSWORD ? "password" : why == NET_REFUSED_KICKED ? "kicked" : "full");
    return;
  }
  vs_handoff_frame(now);
  if (!net_is_open()) return; /* (gone to the new host's game: from the next frame) */
  if (net_host_closed()) {
    vs_off();
    m->vs.state = MENU_VS_OFF, m->vs.n = 0;
    snprintf(m->vs.note, sizeof m->vs.note, "THE HOST CLOSED THE GAME");
    vs_last_set("THE HOST CLOSED THE GAME");
    return;
  }
  const net_lobby *l = net_lobby_now();
  int mismatch_leave = 0; /* (the host on another build: this game leaves the lobby, below) */
  if (l->connected) {
    if (m->vs.state == MENU_VS_CONNECTING) m->vs.state = MENU_VS_LOBBY, m->vs.ready = m->vs.auto_ready, m->vs.pw_ask = 0;    m->vs.n = l->n < MENU_VS_PLAYERS ? l->n : MENU_VS_PLAYERS;
    { /* a player joins the lobby (turning2) or leaves it (error); this machine's own coming in is silent */
      static int prev_n = -1;
      if (m->vs.state != MENU_VS_LOBBY || G.vs_race) prev_n = -1;
      else {
        if (prev_n >= 0 && m->vs.n != prev_n) snd_effect(m->vs.n > prev_n ? "turning2" : "error", 1.0f);
        prev_n = m->vs.n;
      }
    }
    m->vs.me = l->me;
    m->vs.host = l->host;
    m->vs.picker = vs_picker(l);
    for (int i = 0; i < m->vs.n; ++i) {
      const net_player *pl = &l->player[i];
      vs_ascii(m->vs.name[i], sizeof m->vs.name[i], pl->name);
      for (int j = 0, end = pl->profile_len < VS_PROFILE_NAME; j < 5; ++j) {
        end |= pl->profile[VS_PROFILE_CAR + j] == 255;
        m->vs.glyph[i][j] = (short)(end ? -1 : pl->profile[VS_PROFILE_CAR + j]);
      }
      int cmk, ccar, ccol, cstand;
      const cardb_car *car = vs_car(pl, &cmk, &ccar, &ccol, &cstand) ? &CARDB_CARS[cmk][ccar] : NULL;
      char standl[64];
      const cardb_gone *gn = cstand ? vs_gone(pl) : NULL;
      snprintf(standl, sizeof standl, "%s (AS A Z33)", gn ? gn->label : "GEMBALLA");
      vs_ascii(m->vs.car[i], sizeof m->vs.car[i], cstand ? standl : car ? cardb_trim(car, ccol) : "?");
      m->vs.mismatch[i] = i != l->me && !vs_same_build(pl);
      if (m->vs.mismatch[i]) {
        int theirs = pl->profile_len >= VS_PROFILE && pl->profile[VS_PROFILE_BUILD] == 'W' ? pl->profile[VS_PROFILE_BUILD + 1] : 0;
        vs_ascii(m->vs.car[i], sizeof m->vs.car[i], "VERSION MISMATCH");
        static int said[NET_PLAYERS];
        if (i < NET_PLAYERS && said[i] != theirs + 1) said[i] = theirs + 1, fprintf(stderr, "versus: player %d is on protocol %d, this build is on %d: no race together\n", i, theirs, VS_BUILD);
        /* not let into the lobby: a joiner whose host is on another build leaves at once, with a short note; the host turns away a joiner of another
         * build after 3 s (one of this build has left on its own by then, with its note; an older one is told it was removed) */
        if (i == l->host && l->me != l->host) mismatch_leave = theirs ? theirs : -1;
        else if (l->me == l->host && vs_host_is_open()) {
          static unsigned seen_id[NET_PLAYERS];
          static double seen_at[NET_PLAYERS];
          const double tn = now_ms() * 1e-3;
          if (i < NET_PLAYERS && seen_id[i] != pl->id) seen_id[i] = pl->id, seen_at[i] = tn;
          else if (i < NET_PLAYERS && tn - seen_at[i] >= 3.0) {
            seen_id[i] = 0;
            fprintf(stderr, "versus: player %d turned away (protocol %d)\n", i, theirs);
            vs_last_set("TURNED AWAY A PLAYER ON ANOTHER VERSION");
            vs_host_kick(pl->id);
          }
        }
      } else if (i != l->me && !vs_same_data(pl)) { /* (the same build, other race data: no start; the host can kick) */
        m->vs.mismatch[i] = 1;
        vs_ascii(m->vs.car[i], sizeof m->vs.car[i], "DIFFERENT GAME DATA");
        static int said_d[NET_PLAYERS];
        if (i < NET_PLAYERS && !said_d[i]) said_d[i] = 1, fprintf(stderr, "versus: player %d has other race data (a modded game?): no race together\n", i);
      }
      m->vs.racing[i] = pl->status == 1 || pl->status == MENU_VS_LOADED;
      m->vs.ready_of[i] = pl->status == MENU_VS_READY;
      m->vs.ping_of[i] = pl->profile_len > VS_PROFILE_PING ? pl->profile[VS_PROFILE_PING] : 0;
      m->vs.practicing_of[i] = pl->status == MENU_VS_PRACTICE;
      /* the area vote's (menu_vs_status) */
      int host_card = -1, st = menu_vs_status_plain(pl->status, &host_card);
      /* the host's later statuses name the area it chose: a machine that missed the result's brief one has it from them */
      if (i == l->host && i != l->me && host_card >= 0 && m->vs.area_final < 0) m->vs.area_final = host_card;
      if (st == MENU_VS_PRACTICE) st = MENU_VS_READY; /* (PRACTICE: no vote of its own here) */
      m->vs.other_vote[i] = st == MENU_VS_READY ? -1 : st >= MENU_VS_CHOOSING && st < MENU_VS_VOTED ? 0 : st >= MENU_VS_VOTED && st < MENU_VS_OMAKASE ? 1
                            : st >= MENU_VS_OMAKASE && st < MENU_VS_FINAL ? 2 : st >= MENU_VS_FINAL && st < MENU_VS_DAY ? 1 : -1;
      m->vs.other[i] = st == MENU_VS_READY ? 0 : st >= MENU_VS_FINAL ? st - MENU_VS_FINAL : st >= MENU_VS_OMAKASE ? st - MENU_VS_OMAKASE
                       : st >= MENU_VS_VOTED ? st - MENU_VS_VOTED : st - MENU_VS_CHOOSING;
      /* and the time zone vote's */
      m->vs.other_day[i] = st >= MENU_VS_DAY && st < MENU_VS_DAY_VOTED ? 0 : st >= MENU_VS_DAY_VOTED && st < MENU_VS_LOADED ? 1
                           : st >= MENU_VS_DAY_OMAKASE && st < MENU_VS_DAY_OMAKASE + 2 ? 2 : -1;
      m->vs.other_zone[i] = (st - MENU_VS_DAY) & 1;
    }
    if (mismatch_leave) { /* the host is on another build: out of its lobby, with a short note (no lobby of mismatched players) */
      vs_off();
      m->vs.state = MENU_VS_OFF, m->vs.n = 0;
      snprintf(m->vs.note, sizeof m->vs.note, "%s", mismatch_leave > 0 && mismatch_leave < VS_BUILD ? "VERSION MISMATCH: THE HOST NEEDS TO UPDATE" : "VERSION MISMATCH: PLEASE UPDATE THE GAME");
      vs_last_set("VERSION MISMATCH");
      fprintf(stderr, "versus: left the host's lobby: it is on protocol %d, this build on %d\n", mismatch_leave, VS_BUILD);
      return;
    }
    if (m->vs.practice) { /* PRACTICE: its votes and its HP screen its own, a game of one (the lobby's others out of them) */
      const char *pull = vs_practice_pull(m, l);
      if (pull) {
        menu_vs_practice_end(m, pull);
      } else {
        net_lobby solo = *l;
        solo.n = 1, solo.me = solo.host = 0;
        solo.player[0] = l->player[l->me];
        const int n = m->vs.n, me = m->vs.me, host = m->vs.host;
        m->vs.n = 1, m->vs.me = m->vs.host = 0;
        vs_area(m, &solo, now);
        vs_day(m, &solo, now);
        vs_tune(m, &solo, now);
        m->vs.n = n, m->vs.me = me, m->vs.host = host;
      }
      for (int i = 0; i < m->vs.n; ++i)
        if (i != m->vs.me) m->vs.other_vote[i] = m->vs.other_day[i] = -1;
    } else {
      vs_area(m, l, now);
      vs_day(m, l, now);
      vs_tune(m, l, now);
    }
    { int bad = 0; for (int i = 0; i < m->vs.n; ++i) bad |= m->vs.mismatch[i]; if (!bad) vs_last_set("CONNECTED"); }
  }
  double silent = l->connected ? net_silence(now) : now - G.vs_asked;
  /* a host gone without a word (its app closed, its device asleep): back to the search, where
   * it shows again once hosting again (a way back in) */
  if (l->connected && !vs_host_is_open() && m->vs.state == MENU_VS_LOBBY && silent > VS_GONE) {
    fprintf(stderr, "versus: the host went away\n");
    vs_off();
    m->vs.state = MENU_VS_OFF, m->vs.n = 0;
    snprintf(m->vs.note, sizeof m->vs.note, "THE HOST LOST CONNECTION");
    vs_last_set("THE HOST LOST CONNECTION");
    return;
  }
  /* (not yet in: the host has not answered; in the lobby: it went quiet) */
  const char *quiet = m->vs.state == MENU_VS_CONNECTING ? (m->vs.kind == MENU_VS_NET ? "NO ANSWER YET: CHECK THE ROOM CODE" : "NO ANSWER FROM THE HOST YET")
                                                        : "LOST CONTACT WITH THE HOST. WAITING...";
  if (m->vs.state == MENU_VS_CONNECTING) {
    snprintf(m->vs.note, sizeof m->vs.note, "%s", G.vs_trav_note[0] ? G.vs_trav_note : silent > VS_SILENT ? quiet : "CONNECTING TO THE HOST...");
    vs_last_set(silent > VS_SILENT ? (m->vs.kind == MENU_VS_NET ? "NO ANSWER (CHECK THE CODE, FIREWALL, ROUTER)" : "NO ANSWER FROM THE HOST (FIREWALL?)")
                                   : "STILL CONNECTING...");
  }
  else if (silent > VS_SILENT)
    snprintf(m->vs.note, sizeof m->vs.note, "%s", quiet);
  else
    m->vs.note[0] = 0;
  if (m->vs.start) {
    /* the host's START opens the area vote (the others follow its status) */
    m->vs.start = 0;
    int all_ready = 1; /* (every other player has clicked READY: the menu's START already holds for it; this keeps a START from anywhere else to it too) */
    for (int i = 0; i < m->vs.n; ++i) all_ready &= i == l->me || m->vs.ready_of[i] || m->vs.practicing_of[i]; /* (PRACTICE counts as ready: it is pulled into the vote) */
    if (m->vs.state == MENU_VS_LOBBY && l->me == l->host && m->screen == MENU_VS && all_ready) m->vs.area_go = 1;
  }
  net_go go;
  if (m->vs.state == MENU_VS_LOBBY && (m->vs.practice ? vs_practice_go(&go) : net_take_go(&go))) {
    /* the time zone vote's result rides the ramp's top bit */
    int zone = go.ramp >> 7 & 1;
    G.vs_timer_off = go.ramp >> 6 & 1; /* (and bit 6 the host's TIME LIMIT off) */
    G.vs_all_out = go.ramp >> 5 & 1; /* (and bit 5 the host's GO ALL OUT) */
    G.vs_rules = go.rules;
    go.ramp &= 0x1f;
    m->zone = m->zones > 1 ? zone : 0;
    /* and the host's song (a host from before it: each its own) */
    if (go.song) menu_vs_song(m, go.song);
    G.vs_go = go;
    G.vs_wait = G.vs_seen_loaded = 0;
    menu_vs_loading(m);
    /* the cars flying in once it is loaded (MENU_VS_MATCH): the machines' cars and plates */
    m->vs.match_n = go.n < MENU_VS_PLAYERS ? go.n : MENU_VS_PLAYERS;
    m->vs.match_me = go.pcb;
    for (int k = 0; k < m->vs.match_n; ++k) {
      const net_player *pl = &go.player[k];
      const unsigned char *p = pl->profile;
      int cmk, ccar, ccol, stand_in;
      int car = vs_car(pl, &cmk, &ccar, &ccol, &stand_in);
      m->vs.match[k].maker = car ? cmk : -1;
      m->vs.match[k].car = car ? ccar : -1;
      m->vs.match[k].color = car ? ccol : -1;
      m->vs.match[k].power = car && p[3] <= CAR_TUNE_MAX ? p[3] : 0;
      m->vs.match[k].handling = car && p[4] <= CAR_TUNE_MAX ? p[4] : 0;
      for (int j = 0, end = pl->profile_len < VS_PROFILE_NAME; j < 5; ++j) {
        end |= p[VS_PROFILE_CAR + j] == 255;
        m->vs.match[k].glyph[j] = (short)(end ? -1 : p[VS_PROFILE_CAR + j]);
      }
      /* no card name sent (PLAYER n): its ASCII name in the glyphs (the plate had none) */
      if (m->vs.match[k].glyph[0] < 0) {
        char nm[NET_NAME + 1];
        vs_ascii(nm, sizeof nm, pl->name);
        menu_name_glyphs(m->vs.match[k].glyph, nm);
      }
      /* (an older build's: none, the box shows the first) */
      vs_dress_t d = vs_dress(pl);
      if (stand_in) memset(&d, 0, sizeof d); /* (another car's parts) */
      m->vs.match[k].aero = d.aero, m->vs.match[k].mirror = d.mirror, m->vs.match[k].wing = d.wing;
      m->vs.match[k].bonnet = d.bonnet, m->vs.match[k].wheel = d.wheel, m->vs.match[k].neon = d.neon;
      m->vs.match[k].vinyl = d.vinyl;
      m->vs.match[k].cage = d.cage;
      m->vs.match[k].ccolor = !stand_in && pl->profile_len > VS_PROFILE_CC ? pl->profile[VS_PROFILE_CC] : 0;
      { const cardb_gone *gn = stand_in ? vs_gone(pl) : NULL; m->vs.match[k].stock_hp = gn ? gn->hp : vs_blackbird(pl) >= 0 ? CARDB_BLACKBIRD_HP[vs_blackbird(pl)] : vs_drives(pl) ? vs_drives(pl)->hp : 0; }
      m->vs.match[k].title = pl->profile_len >= VS_PROFILE_DRESS ? p[VS_PROFILE_NAME] | p[VS_PROFILE_NAME + 1] << 8 : 0;
    }
    m->vs.ramp = go.ramp < MENU_VS_RAMPS ? go.ramp : 0;
    if (!m->vs.practice) m->vs.km = go.km; /* (PRACTICE's 99 km is no lobby distance) */
    m->course = VS_RAMP_COURSE[m->vs.ramp];
    G.pre_wait = 0;
    fprintf(stderr, "versus: race %u, ramp %d (%s), %s, %d km, %d machines, this one PCB %d\n", go.race, go.ramp,
            menu_vs_ramp_name(m->vs.ramp), m->zone ? "night" : "morning", go.km, go.n, go.pcb);
  }
}

/* A phone's wide menu (app_wide): the 1024x768 layout's 4:3 middle, its outermost columns
 * drawn out over the sides, darkening toward the screen's edges, for the black bars (and the
 * sprites' bits past the arcade's 640). Android's window is multisampled and so can't be
 * copied from: the two columns go by GLES3's blit, to the same place in a texture the screen's
 * size; the iPhone's (GLES2, its own framebuffer) copies them into a texture two wide. */
#ifdef __ANDROID__
#include <EGL/egl.h>
#endif
typedef void (*blit_fn)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
static struct {
  blit_fn blit;
  GLuint prog, tex, fb;
  GLint u_tex, u_dy;
  int w, h, fmt, off;
} SIDES;

#ifdef __ANDROID__
/* the texture (and its framebuffer) for the blit, in sized format fmt (0: RGB8, 1: RGBA8) */
static void sides_target(int fmt) {
  if (SIDES.fb) glDeleteFramebuffers(1, &SIDES.fb);
  if (SIDES.tex) glDeleteTextures(1, &SIDES.tex);
  glGenTextures(1, &SIDES.tex);
  glBindTexture(GL_TEXTURE_2D, SIDES.tex);
  glTexImage2D(GL_TEXTURE_2D, 0, fmt ? 0x8058 /* RGBA8 */ : 0x8051 /* RGB8 */, G.fb_w, G.fb_h, 0, fmt ? GL_RGBA : GL_RGB,
               GL_UNSIGNED_BYTE, NULL);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &SIDES.fb);
  SIDES.w = G.fb_w, SIDES.h = G.fb_h, SIDES.fmt = fmt;
}

/* the two columns into the texture; 0 if the blit was refused */
static int sides_blit(GLint screen, int xl, int xr) {
  while (glGetError() != GL_NO_ERROR) {}
  glBindFramebuffer(GL_FRAMEBUFFER, SIDES.fb);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, SIDES.tex, 0);
  glBindFramebuffer(0x8CA8 /* READ_FRAMEBUFFER */, (GLuint)screen);
#ifdef WMMT_VK
  /* vkgl reads the screen upside down (Vulkan's rows from the top) and so asks Adreno 540's
   * Vulkan for a flipped copy, which gave the column's first row alone: the source flipped
   * here instead, vkgl's copy straight (the texture's rows then from the top: wide_sides'
   * v flipped) */
  SIDES.blit(xl, G.fb_h, xl + 1, 0, xl, 0, xl + 1, G.fb_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  SIDES.blit(xr, G.fb_h, xr + 1, 0, xr, 0, xr + 1, G.fb_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
#else
  SIDES.blit(xl, 0, xl + 1, G.fb_h, xl, 0, xl + 1, G.fb_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  SIDES.blit(xr, 0, xr + 1, G.fb_h, xr, 0, xr + 1, G.fb_h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
#endif
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)screen);
  return glGetError() == GL_NO_ERROR;
}
#else
/* the texture: the two columns side by side */
static void sides_target(int fmt) {
  (void)fmt;
  if (!SIDES.tex) glGenTextures(1, &SIDES.tex);
  glBindTexture(GL_TEXTURE_2D, SIDES.tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 2, G.fb_h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  SIDES.w = G.fb_w, SIDES.h = G.fb_h;
}

/* the two columns into the texture's 0 and 1; 0 if the copy was refused */
static int sides_blit(GLint screen, int xl, int xr) {
  (void)screen;
  while (glGetError() != GL_NO_ERROR) {}
  glBindTexture(GL_TEXTURE_2D, SIDES.tex);
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, xl, 0, 1, G.fb_h);
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 1, 0, xr, 0, 1, G.fb_h);
  return glGetError() == GL_NO_ERROR;
}
#endif

static int sides_ensure_prog(void) {
  if (SIDES.prog) return 1;
  static const char *vs =
    "attribute vec2 aPos; attribute vec2 aUV; attribute float aShade; varying vec2 vUV; varying float vShade;\n"
    "void main() { vUV = aUV; vShade = aShade; gl_Position = vec4(aPos, 0.0, 1.0); }\n";
  /* a little soft up and down, so a line of text across the column doesn't streak */
  static const char *fs =
    "precision highp float; uniform sampler2D uTex; uniform float uDy; varying vec2 vUV; varying float vShade;\n"
    "void main() {\n"
    "  vec2 d = vec2(0.0, uDy);\n"
    "  vec3 c = texture2D(uTex, vUV).rgb * 0.4 + (texture2D(uTex, vUV + d).rgb + texture2D(uTex, vUV - d).rgb) * 0.2\n"
    "         + (texture2D(uTex, vUV + 2.0 * d).rgb + texture2D(uTex, vUV - 2.0 * d).rgb) * 0.1;\n"
    "  gl_FragColor = vec4(c * vShade, 1.0);\n"
    "}\n";
  const char *attribs[] = { "aPos", "aUV", "aShade" };
  SIDES.prog = gl_compile_program(vs, fs, attribs, 3);
  if (!SIDES.prog) return 0;
  SIDES.u_tex = glGetUniformLocation(SIDES.prog, "uTex");
  SIDES.u_dy = glGetUniformLocation(SIDES.prog, "uDy");
  return 1;
}

static void wide_sides(void) {
  int x0 = (int)(G.edge * (float)G.fb_h / 768.0f + 0.5f); /* the layout's x 0 on the screen */
  if (SIDES.off || x0 < 2 || 2 * x0 + 4 > G.fb_w) return;
  if (!SIDES.prog) {
#ifdef __ANDROID__
    SIDES.blit = (blit_fn)eglGetProcAddress("glBlitFramebuffer");
    if (!SIDES.blit || !sides_ensure_prog()) {
      fprintf(stderr, "wide menu sides: no blit or program, black bars\n");
      SIDES.off = 1;
      return;
    }
#else
    if (!sides_ensure_prog()) {
      fprintf(stderr, "wide menu sides: no program, black bars\n");
      SIDES.off = 1;
      return;
    }
#endif
  }
#ifdef __ANDROID__
  if (!SIDES.blit) {
    SIDES.blit = (blit_fn)eglGetProcAddress("glBlitFramebuffer");
    if (!SIDES.blit) { SIDES.off = 1; return; }
  }
#endif
  GLint screen = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &screen);
  int xl = x0 + 1, xr = G.fb_w - x0 - 2; /* a pixel in from the 4:3's edges */
  if (SIDES.w != G.fb_w || SIDES.h != G.fb_h) sides_target(SIDES.fmt);
  if (!sides_blit(screen, xl, xr)) {
    /* the window's format: RGB8 asked, an RGBX surface may count as RGBA8 */
    sides_target(!SIDES.fmt);
    if (!sides_blit(screen, xl, xr)) {
      fprintf(stderr, "wide menu sides: blit refused, black bars\n");
      SIDES.off = 1;
      return;
    }
    fprintf(stderr, "wide menu sides: %s\n", SIDES.fmt ? "RGBA8" : "RGB8");
  }
  glViewport(0, 0, G.fb_w, G.fb_h);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_BLEND);
  glUseProgram(SIDES.prog);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, SIDES.tex);
  glUniform1i(SIDES.u_tex, 0);
  glUniform1f(SIDES.u_dy, 1.5f / (float)G.fb_h);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glEnableVertexAttribArray(0);
  glEnableVertexAttribArray(1);
  glEnableVertexAttribArray(2);
  const float out = 0.55f; /* the shade at the screen's edge (1 at the 4:3's) */
#ifdef __ANDROID__
  float e = 2.0f * (float)x0 / (float)G.fb_w, ul = ((float)xl + 0.5f) / (float)G.fb_w,
        ur = ((float)xr + 0.5f) / (float)G.fb_w;
#else
  float e = 2.0f * (float)x0 / (float)G.fb_w, ul = 0.25f, ur = 0.75f;
#endif
#ifdef WMMT_VK
  const float v0 = 1, v1 = 0; /* (the copy's rows from the top: sides_blit) */
#else
  const float v0 = 0, v1 = 1;
#endif
  const float v[2][20] = {
    { -1, -1, ul, v0, out, -1 + e, -1, ul, v0, 1, -1, 1, ul, v1, out, -1 + e, 1, ul, v1, 1 },
    { 1 - e, -1, ur, v0, 1, 1, -1, ur, v0, out, 1 - e, 1, ur, v1, 1, 1, 1, ur, v1, out },
  };
  for (int s = 0; s < 2; ++s) {
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 20, v[s]);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 20, v[s] + 2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 20, v[s] + 4);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }
  glDisableVertexAttribArray(2);
}

/* a race that cannot go on (the loading wait ran out): the connection closed and the versus screen with the reason */
static void vs_timeout(const char *msg) {
  vs_off();
  G.vs_closed = 0, G.vs_closed_msg = NULL, G.vs_prog_t = 0;
  G.paused = 0;
  snd_quiet();
  hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h);
  menu_vs_closed(&G.menu, msg);
  car_lab_reset();
  G.in_menu = 1;
}

/* Whether the race's other machines have loaded it too: each says so in its lobby status
 * (MENU_VS_LOADED, then 1 again in the race), a machine not in the lobby (gone) not waited for */
#define VS_WAIT_MAX (30 * 60) /* (VS_HANG) */
#define VS_LOADING_MIN 30 /* frames of the loading page at least, after the cars' flying in */
static int vs_others_loaded(void) {
  if (G.menu.vs.practice) return 1; /* (PRACTICE: no one else in its race) */
  const net_lobby *l = net_lobby_now();
  if (!net_is_open() || !l->connected) return 1;
  int all = 1;
  for (int k = 0; k < G.vs_go.n && k < NET_PLAYERS; ++k) {
    if (k == G.vs_go.pcb || (G.vs_seen_loaded >> k & 1)) continue;
    /* Also accept any incoming RACE packet from pcb k in case its single MENU_VS_LOADED HELLO was lost or skipped */
    if (net_race_heard(k)) {
      G.vs_seen_loaded |= 1 << k;
      continue;
    }
    for (int i = 0; i < l->n; ++i) {
      if (l->player[i].id != G.vs_go.player[k].id) continue;
      /* (the host's own server remembers a LOADED the lobby's next update already overwrote with 1) */
      if (l->player[i].status == MENU_VS_LOADED || (vs_host_is_open() && vs_host_loaded(l->player[i].id) > 0)) G.vs_seen_loaded |= 1 << k;
      else all = 0;
    }
  }
  return all;
}

/* PRACTICE's race: the online lobby's players and how each stands, on the left (the lobby goes on: vs_practice_poll) */
static void vs_practice_draw(void) {
  const menu_state *m = &G.menu;
  if (!m->vs.practice || m->vs.n < 1) return;
  float w = G.hud.screen_w, h = G.hud.screen_h, px = 2.0f, x = 0.012f * w, y = 0.02f * h, row = 7.0f * px + 12.0f, bw = 0.27f * w;
  hud_ui_begin(w, h);
  hud_ui_rect(x, y, bw, row + 6.0f, 0.08f, 0.08f, 0.08f, 0.75f); /* (the title's row, then the players' in two greys by turns) */
  hud_ui_text("LOBBY", x + 10, y + 8, px, 1.0f, 0.55f, 0.1f, 1);
  for (int i = 0; i < m->vs.n && i < MENU_VS_PLAYERS; ++i) {
    const float g = i % 2 ? 0.30f : 0.20f;
    hud_ui_rect(x, y + 6.0f + row * (float)(i + 1) - 2.0f, bw, row, g, g, g, 0.75f);
    const int practicing = i == m->vs.me ? 1 : m->vs.practicing_of[i];
    const int ready = !practicing && (i == m->vs.host || m->vs.ready_of[i]);
    const char *tag = m->vs.racing[i] ? "RACING" : practicing ? "PRACTICING" : i == m->vs.host ? "HOST" : ready ? "READY" : "NOT READY";
    float ty = y + 8 + row * (float)(i + 1);
    char nm[24];
    snprintf(nm, sizeof nm, "%s%s", m->vs.name[i], i == m->vs.me ? " (YOU)" : "");
    hud_ui_text(nm, x + 10, ty, px, 1, 1, 1, i == m->vs.me ? 0.75f : 1.0f);
    hud_ui_text(tag, x + bw - 10 - hud_ui_text_width(tag, px), ty, px, practicing ? 0.45f : ready ? 0.5f : 1.0f, practicing ? 0.8f : ready ? 1.0f : 0.75f, practicing ? 1.0f : 0.4f, 1);
  }
  hud_ui_end();
}

/* PRACTICE's race: the lobby's connection kept (this machine's status, the host's relaying when it is the host), the players read for the panel, and
 * whether it is time to go back (G.practice_pull) */
static void vs_practice_poll(void) {
  menu_state *m = &G.menu;
  if (!m->vs.practice || G.practice_pull) return;
  double now = now_ms() * 1e-3;
  if (!net_is_open()) {
    G.practice_pull = "THE GAME CLOSED";
    return;
  }
  char name[NET_NAME + 1];
  unsigned char profile[VS_PROFILE_SENT];
  vs_name(name, sizeof name);
  vs_profile(profile);
  if (vs_host_is_open()) vs_host_poll(now, name);
  net_poll(now, MENU_VS_PRACTICE, name, profile, sizeof profile);
  if (net_host_closed()) {
    G.practice_pull = "THE HOST CLOSED THE GAME";
    return;
  }
  if (net_refused()) {
    G.practice_pull = "THE HOST REMOVED YOU FROM THE GAME";
    return;
  }
  const net_lobby *l = net_lobby_now();
  if (!l->connected) return;
  if (!vs_host_is_open() && net_silence(now) > VS_GONE) {
    G.practice_pull = "THE HOST LOST CONNECTION";
    return;
  }
  m->vs.n = l->n < MENU_VS_PLAYERS ? l->n : MENU_VS_PLAYERS;
  m->vs.me = l->me, m->vs.host = l->host;
  for (int i = 0; i < m->vs.n; ++i) {
    const net_player *pl = &l->player[i];
    vs_ascii(m->vs.name[i], sizeof m->vs.name[i], pl->name);
    m->vs.ready_of[i] = pl->status == MENU_VS_READY;
    m->vs.ping_of[i] = pl->profile_len > VS_PROFILE_PING ? pl->profile[VS_PROFILE_PING] : 0;
    m->vs.practicing_of[i] = pl->status == MENU_VS_PRACTICE;
    m->vs.racing[i] = pl->status == 1 || pl->status == MENU_VS_LOADED;
  }
  G.practice_pull = vs_practice_pull(m, l);
}

/* the race's notice that a machine left it (its car's name: "(car name) has disconnected."), at the top of the screen */
static void vs_left_draw(void) {
  float w = G.hud.screen_w, h = G.hud.screen_h, px = 2.5f, tw = hud_ui_text_width(G.vs_left_msg, px);
  float a = G.vs_left_t < 10 ? (float)G.vs_left_t / 10.0f : G.vs_left_t > 170 ? (float)(180 - G.vs_left_t) / 10.0f : 1.0f;
  if (a <= 0.0f) return;
  hud_ui_begin(w, h);
  hud_ui_rect(0, 0.07f * h, w, 7.0f * px + 28.0f, 0, 0, 0, 0.6f * a);
  hud_ui_text(G.vs_left_msg, 0.5f * (w - tw), 0.07f * h + 14.0f, px, 1.0f, 1.0f, 1.0f, a);
  hud_ui_end();
}

/* a machine of the race that is not in the lobby any more has left (the host takes it out as it hears its BYE, or after its packets stop): its car goes,
 * with the notice; with every other machine gone the round is over (the one left wins), the host's own leaving is the host's closing of the game */
static void vs_left_check(void) {
  const net_lobby *l = net_lobby_now();
  if (!l->connected || G.menu.finish || G.car.race.state != CAR_RACE_RUN) return;
  for (int i = 0; i < G.n_rival; ++i) {
    int k = G.rival_pcb[i];
    if (k < 0 || k >= G.vs_go.n || G.vs_left[k] || k == G.vs_go.pcb) continue;
    int here = 0;
    for (int j = 0; j < l->n; ++j) here |= l->player[j].id == G.vs_go.player[k].id;
    if (here) continue;
    G.vs_left[k] = 1;
    G.vs_left_n++;
    car_link_drop(k);
    int cmk, ccar, ccol, cstand;
    const cardb_car *car = vs_car(&G.vs_go.player[k], &cmk, &ccar, &ccol, &cstand) && !cstand ? &CARDB_CARS[cmk][ccar] : NULL;
    char name[64];
    snprintf(name, sizeof name, "%s", car ? cardb_trim(car, ccol) : G.vs_go.player[k].name);
    for (char *c = name; *c; ++c)
      if (*c == '[') *c = 0;
    for (size_t n = strlen(name); n && name[n - 1] == ' '; --n) name[n - 1] = 0;
    for (char *c = name; *c; ++c) *c = (char)toupper((unsigned char)*c);
    snprintf(G.vs_left_msg, sizeof G.vs_left_msg, "%s HAS DISCONNECTED.", name);
    G.vs_left_t = 1;
    snd_effect("turning4", 1.0f); /* (a player leaves the race) */
    fprintf(stderr, "versus: %s left the race (%d of %d others gone)\n", name, G.vs_left_n, G.n_rival);
    if (G.vs_left_n >= G.n_rival) G.vs_forfeit = 1;
  }
}

/* the race's notice that the host closed the game */
static void vs_closed_draw(void) {
  static const char S[] = "THE HOST CLOSED THE GAME";
  float w = G.hud.screen_w, h = G.hud.screen_h, px = 4.0f, tw = hud_ui_text_width(S, px);
  float a = G.vs_closed < 10 ? (float)G.vs_closed / 10.0f : 1.0f;
  hud_ui_begin(w, h);
  hud_ui_rect(0, 0.5f * h - 60.0f, w, 120.0f, 0, 0, 0, 0.7f * a);
  hud_ui_text(S, 0.5f * (w - tw), 0.5f * h - 3.5f * px, px, 1.0f, 0.55f, 0.1f, a);
  hud_ui_end();
}

/* ---- a ghost battle (src/ghostmenu.h, car_set_ghost): the race the menus set up (G.menu.gb) ---- */
static const signed char GHOST_CITY[GHOST_AREAS] = { CAR_TOKYO, CAR_TOKYO, CAR_TOKYO, CAR_TOKYO, CAR_NAGOYA, CAR_OSAKA, CAR_HAKONE, CAR_FUKUOKA };
/* a course of the area, for what only asks which road it is (the race's own comes from the ghost's start: car_ghost) */
static const signed char GHOST_COURSE[GHOST_AREAS] = { 0, 2, 4, 5, 6, 7, 9, 8 };

/* the ghost's run, asked for on the way to the race: 1 once it is there, or there is none (the game drives the ghost) */
static int ghost_run_in(void) {
  ghost_query *q = &G.gh_q;
  const ghost *w = &G.menu.gb.who;
  if (G.gh_run && (q->who.id[0] != w->id[0] || q->who.id[1] != w->id[1] || q->who.area != w->area)) G.gh_run = 0;
  if (!G.gh_run) {
    memset(q, 0, sizeof *q);
    q->kind = GHOST_Q_RUN, q->who = *w;
    ghost_ask(q);
    G.gh_run = 1;
  }
  if (G.gh_run == 1) {
    int r = ghost_poll(q);
    if (r == GHOST_WAIT) return 0;
    G.gh_run = 2;
    if (r != GHOST_OK || !q->run || !car_run_ok(q->run, q->run_len)) {
      if (w->run_len) fprintf(stderr, "ghost battle: no run to be had (%s), the game drives the ghost\n", r != GHOST_OK ? "the store failed" : !q->run ? "not read" : "not whole");
      q->run = NULL, q->run_len = 0;
    }
  }
  return 1;
}

/* the top bar's notice in a ghost battle (the versus one's: vs_left_draw) */
static void ghost_notice(const char *s) {
  snprintf(G.vs_left_msg, sizeof G.vs_left_msg, "%s", s);
  G.vs_left_t = 1;
  fprintf(stderr, "ghost battle: notice: %s\n", s);
}

/* An online ghost battle, each frame of its race: the server asked whether it is there every LINK_EVERY s (its /api/info, the lightest question).
 * No answer in LINK_WAIT s: the notice that the race may not count online (no crown; its coins and gauge are kept here if the result cannot go),
 * and when it answers again, that it is back. Test: MT3DX_LINK_EVERY=s asks more often */
#define LINK_SLOT 15 /* (http.h's: the server list 0-7, ghosts 9, rankings 10, lobbies 11, punching 12, card crowns 13, the gate 14) */
#define LINK_EVERY (getenv("MT3DX_LINK_EVERY") ? atof(getenv("MT3DX_LINK_EVERY")) : (double)(G.menu.srv.link_s >= 10 ? G.menu.srv.link_s : 20)) /* (the server's pace) */
#define LINK_WAIT 8.0
static void ghost_link_frame(void) {
  menu_state *m = &G.menu;
  static int asked, lost;
  static double at, next;
  if (!G.vs_race && G.vs_left_t && ++G.vs_left_t > 180) G.vs_left_t = 0;
  const int on = m->gb.online && MENU_SRV_GB(m) && !MENU_GATED(m, MENU_OFF_GB) && m->srv.sel >= 0 && m->srv.sel < m->srv.n && m->srv.list[m->srv.sel].url[0] &&
                 G.car.race.state == CAR_RACE_RUN && !m->finish;
  const double t = now_ms() * 1e-3;
  if (!on) {
    if (asked) http_drop(LINK_SLOT), asked = 0;
    if (G.car.race.state != CAR_RACE_RUN) lost = 0, next = 0;
    return;
  }
  if (!asked) {
    if (!next) next = t + LINK_EVERY;
    if (t < next) return;
    char url[100];
    snprintf(url, sizeof url, "%s/api/info", m->srv.list[m->srv.sel].url);
    if (http_start(LINK_SLOT, url, NULL, NULL, 0) == 0) asked = 1, at = t;
    else next = t + LINK_EVERY;
    return;
  }
  int st = 0;
  const char *body = NULL;
  const int r = http_poll(LINK_SLOT, &st, &body, NULL);
  if (r == 0 && t - at < LINK_WAIT) return;
  if (r == 1 && st == 200 && body) pace_set(body); /* (the server's pace, while the answer is still the request's) */
  http_drop(LINK_SLOT), asked = 0;
  next = t + LINK_EVERY;
  const int there = r == 1 && st > 0 && st < 500;
  if (!there && !lost) lost = 1, ghost_notice("CONNECTION LOST: THIS RACE MAY NOT COUNT ONLINE");
  else if (there && lost) lost = 0, ghost_notice("CONNECTION BACK: THIS RACE COUNTS ONLINE");
}

/* the race over: what the store makes of it, once the player's own run is whole (2 s past the goal), and the card with it */
static void ghost_submit_step(void) {
  menu_state *m = &G.menu;
  ghost_query *q = &G.gh_q;
  if (G.gh_submit == 1) {
    size_t len = 0;
    const unsigned char *run = car_ghost_run(&len);
    if (!run && m->finish < 150) return;
    G.gh_res.run = run, G.gh_res.run_len = run ? len : 0;
    ghost who = m->gb.who;
    memset(q, 0, sizeof *q);
    q->kind = GHOST_Q_SUBMIT, q->who = who, q->race = &G.gh_res;
    ghost_ask(q);
    G.gh_run = 0;
    G.gh_submit = 2;
  }
  if (G.gh_submit != 2) return;
  int r = ghost_poll(q);
  if (r == GHOST_WAIT) return;
  G.gh_submit = 0;
  if (r != GHOST_OK) {
    fprintf(stderr, "ghost battle: the result could not be kept\n");
    return;
  }
  if (q->reward.unsent) ghost_notice("THE SERVER DID NOT ANSWER: COINS AND POINTS KEPT, NO CROWN");
  menu_finish_ghost_reward(m, &q->reward);
  menu_dress_win(m, q->reward.levels);
  menu_lvup_check(m);
  title_race_over(TITLE_GHOST, G.gh_res.won, &G.car.race, G.race_course, 0);
  garage_save();
  m->garage_changed = 0;
}

#ifndef FURA_LITE
/* ---- a custom map's loading: a page with a bar, a share of the work each frame, then the race starts with the whole map in ----
 * (until v1.8.0 it went up 4 MB a frame under the race, and the first seconds were an empty world) */
enum { FR_LOAD_OPEN = 1, FR_LOAD_UPLOAD, FR_LOAD_WARM, FR_LOAD_START, FR_LOAD_BAD };
static const dlc_pack *fr_pack(void) { return G.menu.fr_kind ? dlc_course_get(G.menu.fr_map - 5) : dlc_freeroam_map_get(G.menu.fr_map - 5); }

static int map_open(const dlc_pack *pk) {
  char wpk_p[1200], wcl_p[1200];
  const char *wpk_rel = (G.menu.fr_tod && pk->wpk_night[0]) ? pk->wpk_night : pk->wpk_day;
  snprintf(wpk_p, sizeof wpk_p, "%s/%s", pk->dir, wpk_rel);
  snprintf(wcl_p, sizeof wcl_p, "%s/%s", pk->dir, pk->wcl);
  fprintf(stderr, "freeroam: loading custom map %s (%s)\n", pk->id, wpk_rel);
  if (wpk_open(&G.fr_track, wpk_p) == 0 && col_load(&G.fr_col, wcl_p) == 0) return 1;
  fprintf(stderr, "freeroam: failed to load custom map %s / %s\n", wpk_p, wcl_p);
  return 0;
}

/* the map is in: the car and the rest, and off it goes */
static void map_launch(const dlc_pack *pk) {
  G.fr_track.two_sided = 1; /* Custom maps & imported worlds may contain double-sided foliage/fences/roads */
  const cardb_color *col = chosen_color();
  int power = 0, handling = 0;
  menu_tune(&G.menu, &power, &handling);
  car_spec spec = { (unsigned)col->type, col->gears, { 0 }, (int)CARDB_TYRES[cardb_base_pack(col->pack)][6], power, handling };
  spec.own_gears = (G.menu.fr_kind ? G.menu.ta_own_gears : G.menu.own_gears) ? cardlc_gears(col->pack) : 0;
  for (int i = 0; i < 6; ++i) spec.tyres[i] = CARDB_TYRES[cardb_base_pack(col->pack)][i]; /* (a rival's own car has no row of its own) */
  load_pause();
  pack_load_now(col->pack, col->paint != 0);
  load_sync(NULL); /* (car_pack sees it loaded: a rival's own car is not until asked for) */
  int sp_i = (G.menu.fr_spawn >= 0 && G.menu.fr_spawn < pk->n_spawns) ? G.menu.fr_spawn : 0;
  const float def_pos[3] = { 0.0f, 2.0f, 0.0f };
  const float *sp_pos = pk->n_spawns > 0 ? pk->spawns[sp_i].pos : def_pos;
  float sp_yaw = pk->n_spawns > 0 ? pk->spawns[sp_i].yaw : 0.0f;
  float at_pos[4];
  if (getenv("MT3DX_CMAP_AT") && sscanf(getenv("MT3DX_CMAP_AT"), "%f,%f,%f,%f", &at_pos[0], &at_pos[1], &at_pos[2], &at_pos[3]) == 4)
    sp_pos = at_pos, sp_yaw = at_pos[3]; /* (test: start anywhere, in the manifest's units: metres, degrees) */
  int is_track = G.menu.fr_kind && pk->n_gates >= 2;
  if (is_track) { /* the start: 15 m before gate 0, so the car rolls over the line and the timer starts there */
    const dlc_gate *g0 = &pk->gates[0];
    float yr = g0->yaw * 0.01745329252f;
    G.track_start[0] = g0->pos[0] - 15.0f * sinf(yr);
    G.track_start[1] = g0->pos[1];
    G.track_start[2] = g0->pos[2] - 15.0f * cosf(yr);
    G.track_start[3] = g0->yaw;
    sp_pos = G.track_start, sp_yaw = g0->yaw;
  }
  car_set_timer_off(is_track); /* (no time limit on a track: it ends at its own finish, not at TIME UP) */
  car_set_ta_traffic(0);
  car_set_freeroam_unchained(1);
  car_set_roam_traffic(1); /* (a DLC map: its traffic is not done yet; the course's under it is not shown) */
  car_set_rivals(NULL, 0);
  car_set_ten(0, 0, NULL, 0);
  if (car_start(&G.car, 4, G.menu.manual, &spec) != 0) {
    fprintf(stderr, "freeroam: phys_rc car_start failed for custom map\n");
    freeroam_cleanup();
    return;
  }
  car_set_cmap_native(G.menu.cmap_phys); /* (GAMEPLAY > CUSTOM MAP PHYSICS) */
  car_custom_map_attach(&G.fr_col, sp_pos, sp_yaw, pk->kill_y);
  car_skip_countdown(&G.car);

  G.fr_active = 1;
  G.fr_custom_map = 1;
  G.fr_spawn_idx = sp_i;
  if (is_track) track_run_begin(pk);
  snprintf(G.fr_pack_id, sizeof G.fr_pack_id, "%s", pk->id);
  G.track_zone = G.menu.fr_tod ? 1 : 0;
  G.in_menu = 0;
  G.race_frames = 0;
  G.vs_race = 0;
  G.n_rival = 0;
  G.n_ten = 0;
  G.rival = -1;
  load_pause();

  int z = G.track_zone;
  G.rp.fog_far = FOG[0][z].far * 2.0f;
  G.rp.fog_near = FOG[0][z].near * 2.0f;
  memcpy(G.rp.fog_color, FOG[0][z].color, sizeof G.rp.fog_color);
  if (pk->has_fog) { /* the pack's own, in metres; the FOG option moves it as it does a city's */
    const float k = G.menu.fog_lv == MENU_FOG_LIGHT ? 20.0f : 10.0f;
    G.rp.fog_far = pk->fog_far * k, G.rp.fog_near = pk->fog_near * k;
    if (G.menu.fog_lv == MENU_FOG_OFF) G.rp.fog_far = 2e9f, G.rp.fog_near = 1e9f;
    memcpy(G.rp.fog_color, pk->fog_color, sizeof G.rp.fog_color);
  }
  const char *sky_rel = (G.menu.fr_tod && pk->sky_night[0]) ? pk->sky_night : pk->sky_day;
  char sky_p[1200];
  if (sky_rel[0] && dlc_resolve_path(pk->id, sky_rel, sky_p, sizeof sky_p)) { /* the pack's own sky over the city's */
    wpk_free(&G.sky[z]);
    memset(&G.sky[z], 0, sizeof G.sky[z]);
    if (wpk_load(&G.sky[z], sky_p) == 0) G.sky[z].two_sided = G.sky[z].solid = 1;
    else fprintf(stderr, "freeroam: cannot load the sky %s\n", sky_p);
    pack_sky_city = G.extras_city; /* (freeroam_cleanup loads that city's skies again) */
  }
  memcpy(G.rp.grade, MAP_GRADE[0][z], sizeof G.rp.grade);
  G.rp.wet = 0.0f;
  G.race_pack = col->pack;
  G.race_model = car_pack(col->pack);
  sync_hood_bounds(G.race_model);
  wpk_paint(G.race_model, col->paint);
  int set = G.menu.aero[G.menu.maker][menu_slot(&G.menu)];
  if (pack_no_bodyparts(col->pack)) set = 0;
  aero_model(col->pack, set);
  wheel_model(G.menu.wheel[G.menu.maker][menu_slot(&G.menu)]);
  effects_reset(); /* (after G.race_pack: the backfire's exhausts are this car's, not the last race's) */
  snd_set_car((unsigned)col->type, power); snd_set_own(0, cardlc_sound(col->pack));
  snd_set_rev_tone(G.menu.rev_tone_on);
  hud_set_tune(car_tune_hp(CARDB_CARS[G.menu.maker][G.menu.car].hp, power), car_tune_grade(power, handling));
  hud_set_class(G.menu.class_car[G.menu.maker][menu_slot(&G.menu)]);
  hud_set_card(menu_title(&G.menu), G.menu.name);
  hud_set_meter(menu_meter(&G.menu));
  hud_set_car(col->pack, z == 1);
  hud_set_story(0);
  hud_set_ten(-1);
  hud_set_free_drive(1);
  char mm[1200];
  int has_map = pk->minimap[0] && dlc_resolve_path(pk->id, pk->minimap, mm, sizeof mm) &&
                hud_set_custom_map(mm, pk->minimap_bounds, is_track ? pk->gates : NULL, pk->n_gates);
  hud_set_hide_minimap(!has_map); /* (a pack without a minimap.png has none) */
  fprintf(stderr, "freeroam: launched custom map '%s' (%s) at spawn '%s'\n",
          pk->name, G.fr_track.path, pk->n_spawns > 0 ? pk->spawns[sp_i].name : "default");
}

static void map_load_frame(double frame_start) {
  const dlc_pack *pk = fr_pack();
  const int was = G.fr_load;
  load_pause(); /* (the graphics card is this one's alone) */
  if (!pk || menu_map_back(&G.menu)) {
    freeroam_cleanup(); /* (back on the map select, which is still under the page) */
    return;
  }
  if (G.fr_load == FR_LOAD_OPEN && G.menu.map_done > 0) { /* (the page is on the screen by now: this is one long step) */
    if (!map_open(pk)) {
      freeroam_cleanup();
      G.fr_load = FR_LOAD_BAD;
    } else G.fr_load = FR_LOAD_UPLOAD;
  }
  if (G.fr_load == FR_LOAD_BAD) { /* (it says so till a press) */
    menu_map_page(&G.menu, pk->name, -1);
    menu_draw(&G.menu, G.hud.screen_w, G.hud.screen_h, NULL, NULL, NULL);
    return;
  }
#ifdef __SWITCH__
  /* one step a frame, as it was under the race: the whole world at once hung the graphics card (docs/dev/OPTIMIZATION.md R2), and no first draws */
  if (was == FR_LOAD_UPLOAD && wpk_upload(&G.fr_track, 4u << 20)) G.fr_load = FR_LOAD_START;
#else
  GLint screen_fb = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &screen_fb);
  glBindFramebuffer(GL_FRAMEBUFFER, load_fb(0));
  do {
    if (G.fr_load == FR_LOAD_UPLOAD) {
      if (wpk_upload(&G.fr_track, 512u << 10)) G.fr_load = FR_LOAD_WARM;
    } else if (G.fr_load == FR_LOAD_WARM) {
      render_warm_begin();
      if (!wpk_warm(&G.fr_track, 8)) G.fr_load = FR_LOAD_START;
    } else break;
    glFinish();
  } while (now_ms() - frame_start < LOAD_PRE_MS);
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)screen_fb);
  glViewport(0, 0, G.fb_w, G.fb_h);
#endif
  if (was == FR_LOAD_START) {
    menu_map_page(&G.menu, NULL, 0);
    G.fr_load = 0;
    map_launch(pk);
    return;
  }
  menu_map_page(&G.menu, pk->name, G.fr_load == FR_LOAD_OPEN ? 0.001f : 0.99f * wpk_progress(&G.fr_track) + (G.fr_load == FR_LOAD_START ? 0.01f : 0.0f));
  menu_draw(&G.menu, G.hud.screen_w, G.hud.screen_h, NULL, NULL, NULL);
}
#endif

static void savedata_frame(void);
static float menu_dt(float dt);
static void menu_frame(float dt, double frame_start) {
  records_poll(); /* (a file put in the records folder with the game running) */
  glViewport(0, 0, G.fb_w, G.fb_h);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  G.vs_race = G.gh_race = G.dressed = 0;
  G.vs_closed = 0;
  vs_menu();
  online_frame();
  savedata_frame();
#ifndef FURA_LITE
  if (G.fr_load) {
    map_load_frame(frame_start);
    return;
  }
#endif
  /* a versus on its way: the race's course loads under the versus screen's NOW LOADING */
  int vs_load = (G.menu.screen == MENU_VS || G.menu.screen == MENU_VS_MATCH) && G.menu.vs.state == MENU_VS_LOADING;
  /* the time zone select's card, once it stays at rest a moment (or is chosen), picks the map
   * to load; the other's goes a step a frame */
  int rest = G.menu.screen != MENU_BGM || G.menu.deciding || G.menu.card_t >= ZONE_REST;
  /* and the city: the chosen course's (car_course_city), a story race's its series' start
   * (STORYCITY, once its title page names the rival) */
  int city = G.track_city;
  if (G.menu.screen == MENU_VS || G.menu.screen == MENU_VS_MATCH) {
    if (vs_load) city = car_course_city(G.menu.course);
  } else if (G.menu.screen == MENU_BGM && G.menu.vs.day) { /* the area's city, once known */
    if (G.menu.vs.area_final >= 0 || G.menu.vs.me == G.menu.vs.host) city = car_course_city(G.menu.course);
  } else if (G.menu.game == MENU_GAME_STORY) {
    int r = story_rival();
    if (G.menu.screen == MENU_PRE && G.menu.ending == 2) city = STORYCITY[ENDING_SERIES];
    else if (G.menu.screen == MENU_PRE && r >= 0 && RIVALDB[r].series >= 0 && RIVALDB[r].series < STORYCITY_N)
      city = STORYCITY[RIVALDB[r].series];
    /* and its time zone: each story select has its own (STORYNIGHT: chapter 101 morning, 102 night, 103 and 104 morning, 105 night ...), not the last one chosen */
    if (G.menu.screen == MENU_PRE && G.menu.ending != 2 && r >= 0 && RIVALDB[r].select >= 0 && RIVALDB[r].select < 112 && G.menu.zones > 1 && !G.menu.story_day)
      G.menu.zone = STORYNIGHT[RIVALDB[r].select]; /* (unless the time zone select chose one: story_day) */
    if (G.menu.screen == MENU_BGM && G.menu.story_pick >= 0) /* (the time zone select's map: the chapter's city) */
      for (int i = 0; i < RIVALDB_N; ++i)
        if (RIVALDB[i].select == G.menu.story_pick && RIVALDB[i].race == 0 && RIVALDB[i].slot == 0) {
          if (RIVALDB[i].series >= 0 && RIVALDB[i].series < STORYCITY_N) city = STORYCITY[RIVALDB[i].series];
          break;
        }
  } else if (G.menu.game == MENU_GAME_TEN) {
    if (G.menu.screen == MENU_PRE) city = TEN_CITY[menu_ten_course(&G.menu)];
  } else if (G.menu.game == MENU_GAME_GHOST) {
    if (G.menu.screen == MENU_BGM || G.menu.screen == MENU_PRE) city = GHOST_CITY[G.menu.gb.who.area % GHOST_AREAS];
  } else if (G.menu.screen == MENU_BGM || G.menu.screen == MENU_PRE) /* decided, not while browsing */
    city = car_course_city(menu_ta_course(&G.menu));
  if ((G.menu.zone != G.track_zone || city != G.track_city || G.hd_reload) && !G.menu.slide && rest &&
      track_open(city, G.menu.zone) != 0) {
    fprintf(stderr, "no map of city %d zone %d, back to Tokyo's morning\n", city, G.menu.zone);
    G.menu.zone = 0;
    G.menu.zones = 1;
    track_open(CAR_TOKYO, 0);
  }
  if (G.track_old.n_batch || G.track_old.n_tex) wpk_free_step(&G.track_old, TRACK_FREE_STEP);
  /* the race waits on its title page till all it draws is in GL and first-drawn (a cold part
   * cost the race a frame and more on the iPad): the course, its sky and arrow boards, the
   * traffic (warm_step), the chosen car with its paint, and the HUD with the car's meters
   * (hud_warm: the race's first frame took some 100 ms first-drawing them) */
  G.rival = story_rival();
  G.menu.story_sel = G.rival >= 0 && G.menu.game == MENU_GAME_STORY ? RIVALDB[G.rival].select : -1;
  const cardb_color *chosen = chosen_color();
  /* (the HD maps' ASTC packs, some 270 MB, are not streamed under the race: the title page waits
   * for all of one, or PRE_WAIT_MAX; a time zone changed just before had the race start on a
   * map mostly not in, black) */
  int start_in = G.seen.track == 2 || (!G.hd_maps && G.seen.track == 1 && G.seen.start == menu_ta_course(&G.menu) + 1);
  int gh_load = G.menu.screen == MENU_PRE && G.menu.game == MENU_GAME_GHOST;
  if (vs_load || gh_load) start_in = G.seen.track == 2 && city == G.track_city; /* the race starts off the course's start */
  int pre = G.menu.screen == MENU_PRE || vs_load;
  int hud_in = 1;
  if (pre) {
    hud_set_meter(menu_meter(&G.menu));
    hud_set_car(chosen->pack, G.track_zone == 1);
    hud_in = hud_warm(G.hud.screen_w, G.hud.screen_h, HUD_WARM_STEP) == 0;
  }
  if (G.menu.screen == MENU_LAYOUT) { /* (the touch layout editor shows the dials: the chosen car's) */
    hud_set_meter(menu_meter(&G.menu));
    hud_set_car(chosen->pack, 0);
    hud_warm(G.hud.screen_w, G.hud.screen_h, HUD_WARM_STEP);
  }
  int all_in = start_in && hud_in && car_pack(chosen->pack) && paint_ready(chosen->pack, chosen->paint);
  int rows[RACE_ROWS], n_rival = rival_rows(G.rival, rows);
  for (int i = 0; i < n_rival; ++i) {
    int paint, rival = rival_look(rows[i], &paint);
    all_in = all_in && (rival < 0 || (car_pack(rival) && paint_ready(rival, paint)));
  }
  /* a versus': the machines' cars, for their flying in (MENU_VS_MATCH) */
  int match_in = 1;
  for (int k = 0; vs_load && k < G.menu.vs.match_n; ++k) {
    const cardb_color *oc = vs_color(&G.vs_go.player[k]);
    match_in = match_in && (!oc || (car_pack(oc->pack) && paint_ready(oc->pack, oc->paint)));
  }
  all_in = all_in && match_in;
  if (gh_load) { /* a ghost battle's: the ghost's car, its run */
    int gpack, gpaint;
    menu_ghost_look(&G.menu.gb.who, &gpack, &gpaint);
    all_in = all_in && car_pack(gpack) && paint_ready(gpack, gpaint);
    if (!ghost_run_in()) all_in = 0;
  }
  G.pre_wait = pre && !all_in ? G.pre_wait + 1 : 0;
  if (G.menu.screen == MENU_PRE) G.pre_frames++;
  if (G.pre_wait == (G.hd_maps ? PRE_WAIT_HD : PRE_WAIT_MAX))
    fprintf(stderr, "race title: loading still not done (track %d), starting\n", G.seen.track);
  G.menu.ready = all_in || G.pre_wait >= (G.hd_maps ? PRE_WAIT_HD : PRE_WAIT_MAX);
  const double mp0 = now_ms();
  int go = G.restart ? 1 : menu_update(&G.menu, menu_dt(dt)); /* (the pause menu's RESTART: the race starts again at once, the menus as they were) */
#ifndef FURA_LITE
  dlc_import_step();
  car_packs_watch();
#endif
  const double mp1 = now_ms();
  restart_now = G.restart;
  G.restart = 0;
  if (G.menu.local_start_req) {
    G.menu.local_start_req = 0;
    G.local_npc_mode = 0;
    G.local_n = G.menu.local_players + 2;
    if (G.local_n < 2) G.local_n = 2;
    if (G.local_n > car_versus_max()) G.local_n = car_versus_max();
    int nhum = G.menu.local_humans > G.local_n ? G.local_n : G.menu.local_humans < 0 ? 0 : G.menu.local_humans;
    if (nhum > 4) nhum = 4;
    G.local_full_1p = (G.menu.local_cpu_view == 1 && nhum <= 1) || (nhum == 1 && G.local_n > 4); /* (nobody plays: SPECTATE, local_watch) */
    G.local_ai_boost = G.menu.local_ai_boost;
    for (int p = 0; p < G.local_n; ++p) G.local_cpu[p] = p >= nhum;
    local_rules();
    local_seats_open();
    return;
  }
  if (G.menu.npc_start_req) {
    G.menu.npc_start_req = 0;
    G.local_npc_mode = 1;
    G.local_full_1p = 1;
    G.local_n = G.menu.npc_rivals + 2;
    if (G.local_n < 2) G.local_n = 2;
    if (G.local_n > car_versus_max()) G.local_n = car_versus_max();
    G.local_ai_boost = G.menu.npc_boost;
    /* Seat 0: copy P1's saved Single-Player garage car & tune state */
    G.local_cpu[0] = 0;
    G.local_cpu_diff[0] = 0;
    G.local_menu[0] = G.menu;
    G.local_menu[0].local_mp = 1;
    G.local_menu[0].local_seat = 0;
    for (int p = 1; p < G.local_n; ++p) G.local_cpu[p] = 1;
    local_rules();
    local_seats_open();
    return;
  }
  if (G.menu.fr_launch_req) {
    G.menu.fr_launch_req = 0;
    G.menu.fr_race = 1;
    freeroam_cleanup();
    if (G.menu.fr_kind && G.menu.fr_map >= 5) {
      const dlc_pack *ta = dlc_course_get(G.menu.fr_map - 5);
      if (ta && !ta->wcl[0]) { /* Tier A: a stretch of a stock city's road, the arcade's own time attack on it */
        static const int CITY_COURSE_A[5] = { 0, 7, 9, 6, 8 };
        car_set_freeroam_unchained(0);
        car_set_roam_traffic(1);
        car_set_custom_route(ta->route_area, ta->route_start_m, ta->route_len_m, G.menu.fr_traffic);
        car_set_ta_traffic(G.menu.fr_traffic);
        G.fr_active = 0;
        G.fr_custom_map = 0;
        G.dlc_tier_a = 2; /* armed: the race start below takes it up */
        snprintf(G.dlc_course_id, sizeof G.dlc_course_id, "%s", ta->id);
        snprintf(G.dlc_course_name, sizeof G.dlc_course_name, "%s", ta->name);
        G.menu.zone = G.menu.fr_tod ? 1 : 0;
        G.menu.course = CITY_COURSE_A[ta->route_city < 0 || ta->route_city > 4 ? 0 : ta->route_city];
        G.menu.game = MENU_GAME_TA;
        G.menu.screen = MENU_PRE;
        G.menu.t = 0;
        G.menu.bars = 1;
        G.menu.ready = 1;
        fprintf(stderr, "course: Tier A %s (area %d, %.1f km from %.1f km)\n", ta->id, ta->route_area, (double)ta->route_len_m * 0.001, (double)ta->route_start_m * 0.001);
        return;
      }
    }
    if (G.menu.fr_map < 5) {
      /* Stock City Free Roam (Unchained or Arcade Rules) */
      static const int CITY_COURSE[5] = { 0, 7, 9, 6, 8 }; /* Tokyo C1, Osaka, Hakone, Nagoya, Fukuoka */
      int c = CITY_COURSE[G.menu.fr_map < 0 ? 0 : G.menu.fr_map];
      car_set_freeroam_unchained(G.menu.fr_rules == 0);
      car_set_roam_traffic(G.menu.roam_traffic);
      G.fr_active = 1;
      G.fr_custom_map = 0;
      G.menu.zone = G.menu.fr_tod ? 1 : 0;
      G.menu.course = c;
      G.menu.game = MENU_GAME_TA;
      G.menu.screen = MENU_PRE;
      G.menu.t = 0;
      G.menu.bars = 1;
      G.menu.ready = 1;
      return;
    }
#ifndef FURA_LITE
    if (fr_pack()) { /* a custom .F3DLC map, or a DLC course with its own (Tier B; Tier A is above) */
      G.fr_load = FR_LOAD_OPEN;
      menu_map_page(&G.menu, fr_pack()->name, 0);
      map_load_frame(frame_start);
    }
#endif
    return;
  }
  int vs = G.menu.screen == MENU_VS && G.menu.vs.state == MENU_VS_LOADING;
  /* the cars fly in first (MENU_VS_MATCH), once theirs are in, the course loading on under it
   *; then the loading page */
  int match_first = vs && G.menu.vs.match_n >= 2 && !G.menu.vs.match_played;
  if (match_first && (match_in || G.menu.ready)) menu_vs_match(&G.menu);
  if (menu_vs_match_done(&G.menu)) menu_vs_match_back(&G.menu);
  if (match_first) vs = 0;
  /* loaded: it says so (menu_vs_status) and waits for the race's other machines' (one gone from
   * the lobby does not hold it, nor longer than VS_WAIT_MAX); then the race (the loading page
   * shown a moment at least) */
  /* test: MT3DX_VS_LOADSLOW=<s> this machine loads a versus race s seconds late (the others wait for it) */
  static int slow_t;
  slow_t = vs ? slow_t + 1 : 0;
  if (vs && getenv("MT3DX_VS_LOADSLOW") && slow_t < atoi(getenv("MT3DX_VS_LOADSLOW")) * 60) G.menu.ready = 0;
  if (vs && G.menu.ready && !G.menu.vs.loaded) {
    G.menu.vs.loaded = 1;
    G.vs_loaded_sent = 0;
    fprintf(stderr, "versus: race loaded (%d frames)\n", G.menu.t);
  }
  int vs_waiting = vs && G.menu.vs.loaded && !vs_others_loaded();
  if (G.menu.vs.wait_others && !vs_waiting) fprintf(stderr, "versus: the others loaded after %.1f s\n", (float)G.vs_wait / 60.0f);
  G.vs_wait = vs_waiting ? G.vs_wait + 1 : 0;
  if (vs_waiting && G.vs_wait >= VS_WAIT_MAX) { /* the others never loaded it: no race alone, everyone back to try again */
    fprintf(stderr, "versus: the others still loading after %d s, back to the lobby\n", VS_WAIT_MAX / 60);
    G.vs_wait = 0;
    vs_timeout("THE RACE TIMED OUT. PLEASE TRY AGAIN.");
    return;
  }
  G.menu.vs.wait_others = vs_waiting;
  /* Ensure at least one HELLO(MENU_VS_LOADED) has been sent before entering MENU_VS_RACE */
  int vs_ready = vs && G.menu.ready && G.vs_loaded_sent >= 1 && !G.menu.vs.wait_others && G.menu.t >= VS_LOADING_MIN;
  if (vs_ready) go = 1;
  if (G.menu.save_erase) {
    save_erase(G.menu.save_erase);
    G.menu.save_erase = 0;
    G.menu.save_scan = 1;
  }
  if (G.menu.save_scan) {
    save_scan();
    G.menu.save_scan = 0;
  }
  if (G.menu.save_pick) save_take();
  if (G.menu.garage_changed) {
    hq_apply();
    options_save();
    if (bind_dirty()) bind_save(G.save_dir);
    if (ffb_dirty()) ffb_save(G.save_dir);
    garage_save();
    G.menu.garage_changed = 0;
  }
  if (go) {
    if (getenv("MT3DX_CARPICK")) { /* test: the race in the car whose name has this text (its first colour), whatever the card is */
      for (int mk = 0; mk < CARDB_ALL; ++mk)
        for (int ci = 0; ci < CARDB_NCARS[mk]; ++ci)
          if (strstr(CARDB_CARS[mk][ci].label, getenv("MT3DX_CARPICK"))) G.menu.maker = mk, G.menu.car = ci, G.menu.color = 0, mk = CARDB_ALL - 1, ci = 999;
      /* (and MT3DX_CARPICK_COLOR=n its colour n, MT3DX_CARPICK_CC=n the special colour n, MT3DX_CARPICK_AERO=n aero set n: the issue 91 and 89 checks; the
       * last two are the card's slot's, so they stay in the save: a copy of one) */
      const char *e;
      if ((e = getenv("MT3DX_CARPICK_COLOR")) && atoi(e) >= 0 && atoi(e) < CARDB_CARS[G.menu.maker][G.menu.car].ncolors) G.menu.color = atoi(e);
      if ((e = getenv("MT3DX_CARPICK_CC")) && atoi(e) >= 0 && atoi(e) <= CARDB_CARS[G.menu.maker][G.menu.car].ncustom) G.menu.ccolor[G.menu.maker][menu_slot(&G.menu)] = (signed char)atoi(e);
      if ((e = getenv("MT3DX_CARPICK_AERO")) && atoi(e) >= 0 && atoi(e) <= 3) G.menu.aero[G.menu.maker][menu_slot(&G.menu)] = atoi(e);
      fprintf(stderr, "test: the race's car is %s, colour %d, special colour %d, aero %d\n", CARDB_CARS[G.menu.maker][G.menu.car].label, G.menu.color,
              G.menu.ccolor[G.menu.maker][menu_slot(&G.menu)], G.menu.aero[G.menu.maker][menu_slot(&G.menu)]);
    }
    const cardb_color *col = chosen_color();
    int power, handling;
    /* a story race runs on the story's tune (the card's), the time attack on the setting's */
    if (G.menu.game == MENU_GAME_STORY && !vs) menu_story_tune(&G.menu, &power, &handling);
    else menu_tune(&G.menu, &power, &handling);
    if (getenv("MT3DX_FULLTUNE")) { /* (a test: the car fully tuned, balanced, or with the power level given, 10 to 24) */
      int p = atoi(getenv("MT3DX_FULLTUNE"));
      handling = CAR_TUNE_TOTAL - (power = p >= 10 && p <= 24 ? p : CAR_TUNE_TOTAL / 2);
    }
    const int col_base = cardb_base_pack(col->pack); /* (a story rival's own car: its standard one's) */
    car_spec spec = { (unsigned)col->type, col->gears, { 0 }, (int)CARDB_TYRES[col_base][6], power, handling };
    for (int i = 0; i < 6; ++i) spec.tyres[i] = CARDB_TYRES[col_base][i];
    /* a race chosen before the course finished loading waits for the rest */
    load_pause();
    while (G.track_old.n_batch || G.track_old.n_tex) wpk_free_step(&G.track_old, 1u << 30);
    if (!G.track_ready) track_set(wpk_upload(&G.track, (size_t)-1));
    pack_load_now(col->pack, col->paint != 0);
    car_rival rv[CAR_RIVALS];
    G.n_rival = 0;
    memset(G.rival_dress, 0, sizeof G.rival_dress);
    G.n_ten = 0;
    int ten = G.rival == TEN_FIRST, course = menu_ta_course(&G.menu); /* (a card's, or its reverse: issue 73) */
    int gh = !ten && !vs && G.menu.game == MENU_GAME_GHOST;
    /* (a modded car's own gears: free driving and the time attack where chosen; everything else has the arcade's) */
    if (vs ? G.menu.vs.free && G.vs_go.n < 2 && G.menu.own_gears : !ten && G.menu.game == MENU_GAME_TA && G.menu.ta_own_gears) spec.own_gears = cardlc_gears(col->pack);
    car_set_ghost(NULL);
    car_set_ten(0, 0, NULL, 0);
    if (ten) {
      /* the 10-in-a-row: all the level's rivals' models now (one on the road, a new one each
       * round: CSeq::Exec), their tyres for its CRivalSetting::GetSettingPt */
      car_rival tv[CAR_TEN_RIVALS];
      for (int i = 0; i < n_rival && i < CAR_TEN_RIVALS; ++i) {
        memset(&tv[i], 0, sizeof tv[i]);
        G.ten_pack[i] = rival_look(rows[i], &G.ten_paint[i]);
        if (G.ten_pack[i] >= 0) pack_load_now(G.ten_pack[i], G.ten_paint[i] != 0);
        int base_paint, base = rival_base(rows[i], &base_paint);
        tv[i].type = (unsigned)rival_type(rows[i]);
        tv[i].character = rows[i] - TEN_ROW(0);
        tv[i].level = G.menu.ten_level;
        for (int j = 0; base >= 0 && j < 6; ++j) tv[i].tyres[j] = CARDB_TYRES[base][j];
        tv[i].spokes = base >= 0 ? (int)CARDB_TYRES[base][6] : 5;
        G.n_ten++;
      }
      car_set_ten(menu_ten_stage(&G.menu), G.menu.ten_level, tv, G.n_ten);
      course = ten_ta_course();
      if (G.n_ten && G.ten_pack[0] >= 0) {
        G.rival_pack[0] = G.ten_pack[0];
        G.rival_paint[0] = G.ten_paint[0];
        G.n_rival = 1;
      }
      n_rival = 0;
    }
    if (vs) {
      /* the versus: the other machines' cars (their profiles), rivals 0.. in PCB order */
      car_link_car others[CAR_LINK_MACHINES - 1];
      for (int k = 0; k < G.vs_go.n && G.n_rival < CAR_LINK_MACHINES - 1 && G.n_rival < CAR_RIVALS; ++k) {
        if (k == G.vs_go.pcb) continue;
        const net_player *pl = &G.vs_go.player[k];
        const cardb_color *oc = vs_color(pl);
        if (!oc) oc = col;
        car_link_car *o = &others[G.n_rival];
        memset(o, 0, sizeof *o);
        o->pcb = k;
        const cardb_car *drives = vs_drives(pl);
        const int size = cardb_base_pack(drives ? drives->colors[0].pack : oc->pack); /* (the tyres of the car it drives as) */
        o->type = (unsigned)(drives ? drives->colors[0].type : oc->type);
        { const cardb_gone *gn = vs_gone(pl); if (gn && gn->type > 0) o->type = (unsigned)gn->type; /* (a stand-in drives as the car it stands in for: the export
                                                                                                  * build's sim has the Gemballas' ECarTypes, only not their models) */
          if (vs_blackbird(pl) >= 0) o->type = (unsigned)CARDB_BLACKBIRD_TYPE[vs_blackbird(pl)];
          fprintf(stderr, "versus: machine %d drives %s, drawn as %s (ECarType %u)%s\n", k, gn ? gn->label : "its car", pack_name(oc->pack), o->type,
                  gn ? ": a car this build has not" : vs_color(pl) ? "" : ": a car this build does not know, as this machine's own"); }
        for (int j = 0; j < 6; ++j) o->tyres[j] = CARDB_TYRES[size][j];
        o->spokes = (int)CARDB_TYRES[size][6];
        o->power = pl->profile_len >= VS_PROFILE_CAR && pl->profile[3] <= CAR_TUNE_MAX ? pl->profile[3] : 0;
        o->handling = pl->profile_len >= VS_PROFILE_CAR && pl->profile[4] <= CAR_TUNE_MAX ? pl->profile[4] : 0;
        G.rival_pack[G.n_rival] = oc->pack;
        G.rival_pcb[G.n_rival] = k;
        G.rival_paint[G.n_rival] = oc->paint;
        pack_load_now(oc->pack, oc->paint != 0);
        /* dressed up as its player's (the profile's; its aero and wheels in now) */
        G.rival_dress[G.n_rival] = vs_dress(pl);
        { int smk, scar, scol, stand_in; if (vs_car(pl, &smk, &scar, &scol, &stand_in) && stand_in) memset(&G.rival_dress[G.n_rival], 0, sizeof G.rival_dress[G.n_rival]); } /* (a stand-in: another car's parts) */
        G.rival_tune[G.n_rival][0] = o->power, G.rival_tune[G.n_rival][1] = o->handling;
        menu_aero_want(oc->pack, G.rival_dress[G.n_rival].aero);
        if (G.rival_dress[G.n_rival].wheel) wheel_model(G.rival_dress[G.n_rival].wheel);
        G.n_rival++;
      }
      memset(G.vs_left, 0, sizeof G.vs_left);
      G.vs_left_n = G.vs_left_t = G.vs_forfeit = 0;
      car_link_io io = { vs_link_send, vs_link_receive, NULL };
      if (G.menu.vs.practice) io.send = NULL, io.receive = NULL; /* (PRACTICE: this machine's alone, nothing to the lobby's host) */
      car_set_versus(G.vs_go.pcb, others, G.n_rival, G.vs_go.ramp, (float)G.vs_go.km, G.vs_go.seed, &io);
      n_rival = 0;
    }
    if (gh) { /* a ghost battle: the other player's ghost is rival 0, in its own parts */
      const ghost *g = &G.menu.gb.who;
      int pack, paint;
      menu_ghost_look(g, &pack, &paint);
      const cardb_car *gc = &CARDB_CARS[g->maker][g->car];
      car_ghost cg;
      memset(&cg, 0, sizeof cg);
      cg.type = (unsigned)gc->colors[g->color >= 0 && g->color < gc->ncolors ? g->color : 0].type;
      for (int j = 0; j < 6; ++j) cg.tyres[j] = CARDB_TYRES[cardb_base_pack(pack)][j];
      cg.spokes = (int)CARDB_TYRES[cardb_base_pack(pack)][6];
      cg.power = g->power, cg.handling = g->handling;
      cg.ramp = GHOSTDB_RAMP[g->ramp].eramp;
      cg.rate = (float)g->route / (float)GHOSTDB_RAMP[g->ramp].routes;
      cg.tutorial = G.menu.gb.tutorial;
      cg.crown = g->crown;
      cg.crown_hours = g->crown && g->when > 0 && (long long)time(NULL) > g->when ? (int)(((long long)time(NULL) - g->when) / 3600) : 0; /* (a clock behind the server's: 0, not a huge count) */
      if (g->crown && g->decay_h > 0) cg.crown_hours = g->decay_h - 1; /* (the server's count: its owner's decay) */
      if (ghost_run_in()) cg.run = G.gh_q.run, cg.run_len = G.gh_q.run_len; /* (a store still not answering as the title page gave up waiting: none) */
      car_set_ghost(&cg);
      course = GHOST_COURSE[g->area % GHOST_AREAS];
      G.rival_pack[0] = pack, G.rival_paint[0] = paint;
      G.rival_dress[0] = (vs_dress_t){ g->aero, g->mirror, g->wing, g->bonnet, g->wheel, g->neon, g->vinyl };
      G.rival_tune[0][0] = g->power, G.rival_tune[0][1] = g->handling;
      pack_load_now(pack, paint != 0);
      menu_aero_want(pack, g->aero);
      if (g->wheel) wheel_model(g->wheel);
      G.n_rival = 1;
      n_rival = 0;
      menu_ghost_me(&G.menu, &G.menu.gb.me);
      G.menu.gb.me.area = g->area, G.menu.gb.me.ramp = g->ramp, G.menu.gb.me.route = g->route;
      if (cg.tutorial) ghost_set_tutorial(1);
    }
    G.gh_submit = 0;
    for (int i = 0; i < n_rival; ++i) {
      int k = G.n_rival, pack = rival_look(rows[i], &G.rival_paint[k]);
      if (pack < 0) continue;
      G.rival_pack[k] = pack;
      pack_load_now(pack, G.rival_paint[k] != 0);
      const rivaldb_rival *r = &RIVALDB[rows[i]];
      memset(&rv[k], 0, sizeof rv[k]);
      rv[k].type = (unsigned)r->type;
      rv[k].character = r->character;
      rv[k].level = menu_story_loop(&G.menu);
      rv[k].losses = menu_story_losses(&G.menu);
      rv[k].series = r->series;
      /* the tyres of the car select's model of its type (a rival's own car is that body, dressed) */
      int base_paint, base = rival_base(rows[i], &base_paint);
      for (int j = 0; base >= 0 && j < 6; ++j) rv[k].tyres[j] = CARDB_TYRES[base][j];
      rv[k].spokes = base >= 0 ? (int)CARDB_TYRES[base][6] : 5;
      if (G.menu.ending == 2) rv[k].series = ENDING_SERIES, rv[k].character = ENDING_CHARA[k & 1];
      G.n_rival++;
    }
    load_sync(NULL);
    /* the time attack's traffic (the course select's TRAFFIC key) */
    G.race_traffic = !ten && !vs && G.menu.game == MENU_GAME_TA && G.menu.ta_traffic;
    car_set_ta_traffic(G.race_traffic);
    car_set_timer_off(vs ? G.vs_timer_off : !G.menu.timer_on); /* (GAME OPTIONS > TIME LIMIT; a versus takes its host's own) */
    car_set_go_all_out(vs && G.vs_all_out);
    car_set_vs_traffic(!vs || !(G.vs_rules & NET_RULE_NO_TRAFFIC), vs ? NET_RULE_DENSITY(G.vs_rules) : 0);
    /* clRaceThread::finiStory's CSeq::End for the episode's race before this one (the sim still
     * holds it): a race suspended at the episode's distance saves its carry-over, which this one
     * starts from (the odometer, time, places and rivals: the B series, ytConfigStory's
     * Suspend_Carryover true). Without it episode 35's second race ran its whole 25 km from
     * Daikoku and met a junction its route never reaches (5.3 km to go: stuck) */
    if (!ten && !vs && G.menu.game == MENU_GAME_STORY) car_story_end(G.story_race == 0 || bench_on()); /* (the benchmark starts at an episode's second race: nothing carried over) */
    car_set_rivals(rv, ten || vs || gh ? 0 : G.n_rival);
    int lab_allowed = (!ten && !vs && G.menu.game == MENU_GAME_TA) || (vs && G.menu.vs.free);
    if (G.menu.lab_active && lab_allowed) menu_lab_apply(&G.menu);
    else { G.menu.lab_active = 0; car_lab_reset(); }
    int race_manual = (vs && G.menu.vs.ai_driver > 0) ? 0 : G.menu.manual;
#ifndef FURA_LITE
    /* a DLC Tier A route: armed by the DLC COURSES launch, kept over a pause menu RESTART, dropped by any other race */
    if (G.dlc_tier_a == 2 || (G.dlc_tier_a == 1 && restart_now)) {
      const dlc_pack *ta = NULL;
      for (int i = 0; i < dlc_course_count() && !ta; ++i) {
        const dlc_pack *c = dlc_course_get(i);
        if (c && !c->wcl[0] && !strcmp(c->id, G.dlc_course_id)) ta = c;
      }
      if (ta) car_set_custom_route(ta->route_area, ta->route_start_m, ta->route_len_m, G.menu.fr_traffic), G.dlc_tier_a = 1;
      else G.dlc_tier_a = 0;
    } else {
      G.dlc_tier_a = 0;
    }
#endif
    car_set_freeroam_unchained(vs && G.menu.vs.free && G.menu.fr_rules == 0);
    car_set_roam_traffic(G.menu.roam_traffic); /* (Open Roam's TRAFFIC pill; only an Open Roam race looks at it) */
    if (car_start(&G.car, course, race_manual, &spec) != 0) {
      fprintf(stderr, "course %d failed to start\n", course);
      if (vs) menu_vs_loading(&G.menu), G.menu.vs.state = MENU_VS_LOBBY;
      else menu_open(&G.menu);
    } else {
      if (vs && G.menu.vs.free && G.menu.fr_rules == 0) car_skip_countdown(&G.car);
      G.vs_race = vs ? G.n_rival : 0;
      G.gh_race = gh, G.dressed = vs || gh;
      effects_reset();
      if (G.vs_race && G.menu.vs.ai_driver > 0) {
        int aid = G.menu.vs.ai_driver - 1;
        ai_reset(&G.vs_ai, G.vs_go.pcb, aid, G.vs_go.seed ^ G.vs_id);
        fprintf(stderr, "versus: AI driver enabled (%s, pcb %d)\n", ai_diff_name(aid), G.vs_go.pcb);
      }
      G.vs_prog_t = 0;
      story_cut_start();
      if (vs) G.menu.vs.state = MENU_VS_RACE;
      fprintf(stderr, "race: course %d (%s), %s colour %d, power %d handling %d, %s (slot %d, full tune %d, story tune %d/%d)\n", course,
              G.menu.official ? "official machine" : "personal best", CARDB_CARS[G.menu.maker][G.menu.car].label,
              G.menu.color, power, handling, G.menu.manual ? "MT" : "AT", menu_slot(&G.menu), G.menu.tune_full[G.menu.maker][menu_slot(&G.menu)],
              G.menu.st_power[G.menu.maker][menu_slot(&G.menu)], G.menu.st_handling[G.menu.maker][menu_slot(&G.menu)]);
      G.in_menu = 0;
      load_pause(); /* the race loads nothing more (its own first draws aside) */
      /* the car models stay for the car select after the race (unless iOS warned), only the
       * other cars' paints go */
      if (G.low_memory) car_packs_trim(0, NULL);
      else car_paints_trim(NULL, 1);
      /* the map's fog, and its time zone for the next start */
      int z = G.track_zone;
      G.rp.fog_far = FOG[G.track_city][z].far;
      G.rp.fog_near = FOG[G.track_city][z].near;
      /* FOG (issue 82): LIGHT starts and ends it twice as far off; OFF none (the sky's far-off fog). The colours are the arcade's own FogParam: Tokyo's
       * night has its day's blue, Fukuoka's day a black one */
      if (G.menu.fog_lv == MENU_FOG_LIGHT) G.rp.fog_far *= 2.0f, G.rp.fog_near *= 2.0f;
      else if (G.menu.fog_lv == MENU_FOG_OFF) G.rp.fog_far = 2e9f, G.rp.fog_near = 1e9f;
      memcpy(G.rp.fog_color, FOG[G.track_city][z].color, sizeof G.rp.fog_color);
      memcpy(G.rp.grade, MAP_GRADE[G.track_city][z], sizeof G.rp.grade);
      G.rp.wet = G.console && z && G.menu.wet_on ? 0.75f : 0.0f; /* (a night's road shines with its lights) */
      char path[1200];
      snprintf(path, sizeof path, "%s/timezone", G.save_dir);
      FILE *tz = G.menu.game == MENU_GAME_STORY ? NULL : fopen(path, "w"); /* (a story's own zone is not the player's choice: the next start keeps the last one chosen) */
      if (tz) {
        fputc('0' + z, tz);
        fclose(tz);
      }
      G.race_model = car_pack(col->pack);
      sync_hood_bounds(G.race_model);
      wpk_paint(G.race_model, col->paint);
      int set = G.menu.aero[G.menu.maker][menu_slot(&G.menu)];
      if (pack_no_bodyparts(col->pack)) set = 0;
#ifdef WMMT_EGL
      if (getenv("WMMT_AERO")) set = atoi(getenv("WMMT_AERO")); /* test: this aero set */
#endif
      aero_model(col->pack, set);
      wheel_model(G.menu.wheel[G.menu.maker][menu_slot(&G.menu)]);
      for (int i = 0; i < CAR_RIVALS; ++i) {
        G.rival_model[i] = i < G.n_rival ? car_pack(G.rival_pack[i]) : NULL;
        if (G.rival_model[i] && !ten && !vs && !gh)
          fprintf(stderr, "rival %d: %s (%s), select %d race %d\n", i + 1, RIVALDB[rows[i]].name,
                  pack_name(G.rival_pack[i]), RIVALDB[rows[i]].select, RIVALDB[rows[i]].race);
      }
      /* the car's own engine sound, meters (morning or night) and gear pattern */
      snd_set_car((unsigned)col->type, power); snd_set_own(0, cardlc_sound(col->pack));
      snd_set_rev_tone(G.menu.rev_tone_on); /* (GAME OPTIONS > REV LIMIT BUZZER) */
      { /* GRAPHICS > DRAW DISTANCE: the maps' draw ranges and the far plane */
        const int s = G.menu.view_far >= 0 && G.menu.view_far < MENU_FAR_STEPS ? G.menu.view_far : 0;
        for (int i = 0; i < 3; ++i) G.rp.range[i] = G.range_base[i] * MENU_FAR_K[s];
        G.view_far = 20000.0f * MENU_FAR_K[s];        if (s) fprintf(stderr, "graphics: draw distance x%.1f (ranges %.0f %.0f %.0f, far %.0f)\n", MENU_FAR_K[s], G.rp.range[0], G.rp.range[1], G.rp.range[2], G.view_far);
      }
      hud_set_tune(car_tune_hp(CARDB_CARS[G.menu.maker][G.menu.car].hp, power), car_tune_grade(power, handling));
      hud_set_turbo(power >= 1); /* (IsTuned's TUNE_ID 1: the boost dial from the first power tune) */
      hud_set_steps(vs_r35(G.menu.maker, G.menu.car) ? power : -1, handling); /* (clEffCarType::isR35) */
      hud_set_class(G.menu.class_car[G.menu.maker][menu_slot(&G.menu)]);
      hud_set_card(menu_title(&G.menu), G.menu.name);
      hud_set_meter(menu_meter(&G.menu));
      hud_set_car(col->pack, z == 1);
      hud_set_course(course);
      hud_set_story(G.menu.story_sel >= 0 || vs || gh); /* a versus: the story's console (no records) */
      hud_set_tg(gh);
      {
        int chara[CAR_RIVALS] = { 0 };
        unsigned char shown[CAR_RIVALS] = { 0 };
        int n = 0;
        for (int i = 0; !ten && G.menu.story_sel >= 0 && i < G.n_rival && i < CAR_RIVALS; ++i) {
          int slot = RIVALDB[rows[i]].slot;
          if (slot < 0 || slot >= CAR_RIVALS) continue;
          chara[slot] = RIVALDB[rows[i]].character;
          shown[slot] = STORYINFO_SHOWN[rows[i]];
          if (slot + 1 > n) n = slot + 1;
        }
        hud_set_story_rivals(chara, shown, n, G.menu.story_sel);
      }
      hud_set_ten(ten ? G.menu.ten_level : -1);
      hud_set_free_drive(vs && MENU_VS_SOLO(&G.menu));
      hud_set_hide_minimap(0);
      {
        /* a versus: the other machines' boxes (clJoinConsole), in PCB order as car_set_versus has
         * them (a car this app does not know: its own, as the race has it); the tune's steps
         * with an R35 in the race (its or this one) */
        hud_vs_box box[CAR_RIVALS] = { 0 };
        int n = 0, r35 = vs_r35(G.menu.maker, G.menu.car);
        for (int k = 0; vs && k < G.menu.vs.match_n && n < CAR_RIVALS; ++k) {
          if (k == G.menu.vs.match_me) continue;
          const typeof(G.menu.vs.match[0]) *o = &G.menu.vs.match[k];
          int known = o->maker >= 0, mk = known ? o->maker : G.menu.maker, c = known ? o->car : G.menu.car;
          int power = known ? o->power : 0, handling = known ? o->handling : 0;
          hud_vs_box *b = &box[n++];
          for (int j = 0; j < 5; ++j) b->name[j] = o->glyph[j];
          b->title = o->title;
          b->plate = cardb_plate(&CARDB_CARS[mk][c], known ? o->color : G.menu.color);
          b->hp = car_tune_hp(known && o->stock_hp > 0 ? o->stock_hp : CARDB_CARS[mk][c].hp, power); /* (a stand-in's: the real car's) */
          b->grade = car_tune_grade(power, handling);
          b->power = power, b->handling = handling;
          b->steps = r35 || vs_r35(mk, c);
          b->seat = k;
          b->rival = n - 1;
          b->crown = 0;
        }
        if (gh) { /* the ghost's */
          const ghost *g = &G.menu.gb.who;
          hud_vs_box *b = &box[n++];
          memcpy(b->name, g->name, sizeof b->name);
          b->title = g->title, b->plate = cardb_plate(&CARDB_CARS[g->maker][g->car], g->color);
          b->hp = car_tune_hp(CARDB_CARS[g->maker][g->car].hp, g->power), b->grade = car_tune_grade(g->power, g->handling);
          b->power = g->power, b->handling = g->handling;
          b->steps = r35 || vs_r35(g->maker, g->car);
          b->seat = 1;
          b->rival = n - 1;
          b->crown = g->crown ? 1 + g->area : 0;
        }
        hud_set_vs(box, n, n + 1);
      }
      records_show(course);
      hud_set_ta_name(NULL);
#ifndef FURA_LITE
      if (G.dlc_tier_a == 1) { /* a DLC route: its own record, its own name over the stock course's */
        int b = app_dlc_best_ms(G.dlc_course_id, G.car.own_gears != 0, NULL);
        hud_set_records((float)b * 0.001f, (float)b * 0.001f);
        hud_set_ta_name(G.dlc_course_name);
      }
#endif
      G.race_pack = col->pack;
      effects_reset(); /* (again: the car's pack and the versus' dress known now) */
      if (G.story_race == 0) { /* (a select's second race: the card as the first started) */
        title_card_now(&G.title_pre);
        G.title_odo0 = title_odo();
      }
      G.top_kmh = 0;
      G.time_shown = (int)G.car.race.time_left;
      G.count_shown = 0;
      G.sign = 0;
      G.sign_t = 0;
      G.ten_rival_on = -1;
      G.ten_freeze = G.ten_beaten_on = G.ten_bgm_off = 0;
      G.ten_bgm_round = 0;
      G.ten_mute = G.n_ten != 0;
      G.ten_white = G.n_ten ? 1 : 0;
      G.race_spec = spec;
      memcpy(G.race_rv, rv, sizeof rv);
      G.race_nrv = ten || vs || gh ? 0 : G.n_rival;
      G.race_course = course;
      G.period_fade = G.menu.pre_fade;
      G.period_in = G.period_fade ? MOVIE_FADE : 0;
      G.epilogue = G.epi_hold = 0;
      G.menu.pre_fade = 0;
      if (G.menu.ending == 2) {
        movie_open(111, 0, rows, n_rival);
        G.menu.ending_t = G.menu.ending_skip = 0;
        if (G.movie_len <= 0) fprintf(stderr, "story ending: no movie, the staff roll alone\n");
      } else if (!ten && G.menu.game == MENU_GAME_STORY && G.rival >= 0)
        movie_open(RIVALDB[G.rival].select, G.story_race, rows, n_rival);
      perf_open();
      return;
    }
  }
  const double mp2 = now_ms();
  menu_scene scene;
  int has3d = menu_scene3d(&G.menu, &scene);
  menu_aero_sync(has3d ? &scene : NULL);
  wheel_sync(has3d ? &scene : NULL);
  get_wheel_model(has3d ? scene.get_wheel : 0);
  model_sync(&G.coin, &G.coin_ok, "coin.wpk", has3d && scene.coin);
  model_sync(&G.tgfloor, &G.tgfloor_ok, "tgfloor.wpk", has3d && scene.tgfloor);
  load_wants want;
  load_wants_now(has3d ? &scene : NULL, &want);
  if (G.low_memory) car_packs_trim(1, &want);
  car_dlc_trim(&want);
  car_paints_trim(&want, 0);
  const double mp3 = now_ms();
  load_sync(&want);
  livery_sync(has3d ? &scene : NULL);
  const double mp4 = now_ms();
  /* NOW LOADING: the car select's cars on show, or the race title's course */
  int waiting = (has3d && G.menu.screen != MENU_MAKER && !scene_ready(&scene)) || (G.menu.screen == MENU_PRE && !G.menu.ready);
  G.menu.loading = waiting ? G.menu.loading + 1 : 0;
  G.menu.maker_ready = has3d && scene_ready(&scene);
  G.load_hurry = waiting || pre || menu_booting(&G.menu);
  G.load_wait = has3d && waiting;
  if (G.menu.screen != MENU_COURSE && G.menu.screen != MENU_TEN_COURSE && G.menu.screen != MENU_VS_AREA) G.mini_shown = NULL;
  menu_draw(&G.menu, G.hud.screen_w, G.hud.screen_h, has3d ? menu_draw3d : NULL, &scene, mini_draw);
  if (G.edge > 0 && !menu_photo_bg() && !anm_wide_drawn()) wide_sides();
  const double mp5 = now_ms();
  MPROF.load_ms = MPROF.wait_ms = 0, MPROF.units = 0, MPROF.unit_max = 0, MPROF.slow_kind = "";
  if (!G.loader) load_step(frame_start);
  const double took = now_ms() - frame_start;
  if (took > (mprof_on() > 2 ? 0.0 : mprof_on() ? 12.0 : G.load_hurry ? 40.0 : 25.0)) /* (a hurried frame, the boot logos' or the race title's, loads for LOAD_PRE_MS on purpose) */
    fprintf(stderr, "slow menu frame: screen %d %.1f ms: before %.1f update %.1f between %.1f scene %.1f load_sync %.1f draw %.1f loading %.1f (%.1f waiting for the GPU, %d steps, slowest %.1f%s%s)\n",
            G.menu.screen, took, mp0 - frame_start, mp1 - mp0, mp2 - mp1, mp3 - mp2, mp4 - mp3, mp5 - mp4, MPROF.load_ms, MPROF.wait_ms, MPROF.units, MPROF.unit_max,
            *MPROF.slow_kind ? " " : "", MPROF.slow_kind);
}

/* clCarDispManager::setupCar gives every car its shadow (clRenderShadow::createShadow) at
 * scale 1, 1.5 units below the car in world space */
#define SHADOW_DROP 1.5f

static inline void lab_scale_mat(mat4 *m, float s) {
  if (s == 1.0f) return;
  for (int col = 0; col < 3; ++col) {
    m->m[col * 4 + 0] *= s;
    m->m[col * 4 + 1] *= s;
    m->m[col * 4 + 2] *= s;
  }
}

static inline void lab_scale_body(const float body[16], float s, float out[16]) {
  mat4 m;
  memcpy(m.m, body, sizeof m.m);
  lab_scale_mat(&m, s);
  memcpy(out, m.m, sizeof m.m);
}

static void lab_scale_effect(const float body[16], const car_effect *in, float s, float tyre_r, car_effect *out) {
  *out = *in;
  if (s == 1.0f) return;
  /* In SInfoCarDisp (c->body), y_local = 0 is the tarmac contact plane (SPOT_Y = 0). */
  const float g[3] = { body[12], body[13], body[14] };
  float r_fix = (tyre_r > 0.0f ? tyre_r : 3.0f) * (1.0f - s);
  for (int w = 0; w < 4; ++w) {
    float *mw = out->wheel[w];
    for (int j = 0; j < 3; ++j) mw[12 + j] = g[j] + (in->wheel[w][12 + j] - g[j]) * s;
    /* track_step subtracts unscaled S.radius[k] from mw[13]; compensate so tracks stay on tarmac */
    mw[13] += r_fix;
    for (int col = 0; col < 3; ++col) {
      mw[col * 4 + 0] *= s;
      mw[col * 4 + 1] *= s;
      mw[col * 4 + 2] *= s;
    }
  }
}

static void shadow_of_scaled(const mat4 *vp, const float *body, float sc, mat4 *out) {
  mat4 m;
  memcpy(m.m, body, sizeof m.m);
  if (sc != 1.0f) {
    lab_scale_mat(&m, sc);
    m.m[13] -= SHADOW_DROP * sc;
  } else {
    m.m[13] -= SHADOW_DROP;
  }
  *out = mat4_mul(*vp, m);
}

/* within far of the eye (a car's origin) */
static int near_eye(const float *m, const float *eye, float far) {
  float d[3] = { m[12] - eye[0], m[13] - eye[1], m[14] - eye[2] };
  return d[0] * d[0] + d[1] * d[1] + d[2] * d[2] <= far * far;
}

/* one pass of the race's cars, seen from eye_pos: the player's own (own: not from its roof),
 * the rivals' and the traffic's (those within far, 0 all) */
#ifndef FURA_LITE
/* the car packs' characters who run (WPK_POSE): what each one's legs are doing, by its place in the race (0 the player's, 1 + i a rival's; split screen: the
 * seat). The gaits, their speeds and the pace of the steps are kaiffu's (ac_ksanim.c), which are a human's slowed down for the speeds here */
static struct { float at[3], kmh, phase; int gait, pose; } RUN[16];
/* a moment on, dt seconds: hold: a replay, which may stand still in the middle of a step. foot: car_state's */
static void run_step(int k, const wpk_scene *model, const float *body, float dt, int hold, float *foot) {
  if (!model || !model->n_poses || k >= (int)(sizeof RUN / sizeof RUN[0])) return;
  const float dx = body[12] - RUN[k].at[0], dy = body[13] - RUN[k].at[1], dz = body[14] - RUN[k].at[2], way = sqrtf(dx * dx + dy * dy + dz * dz);
  if (dt <= 0 || (hold && way < 1e-4f)) return;
  memcpy(RUN[k].at, body + 12, sizeof RUN[k].at);
  const float kmh = way * 0.1f / dt * 3.6f;
  if (kmh > 600.0f) return; /* (put somewhere else) */
  RUN[k].kmh += (kmh - RUN[k].kmh) * (1.0f - expf(-8.0f * dt));
  const float v = RUN[k].kmh, UP[3] = { 1.5f, 40.0f, 120.0f };
  int g = RUN[k].gait;
  while (g < 3 && v > UP[g]) ++g;
  while (g > 0 && v < 0.85f * UP[g - 1]) --g;
  RUN[k].gait = g;
  if (!g) {
    RUN[k].phase = 0, RUN[k].pose = 0;
    return;
  }
  const float was = RUN[k].phase, now = was + dt * (0.35f + 2.25f * v / (v + 90.0f)), other = 0.4583f; /* (where the other foot lands: tools' runner.py) */
  if (foot && (now >= 1.0f || (was < other && now >= other))) *foot = v;
  RUN[k].phase = now - floorf(now);
  RUN[k].pose = 1 + (g - 1) * RUN_STEPS + (int)(RUN[k].phase * RUN_STEPS) % RUN_STEPS;
}
/* every car of a replay's moment (split screen's are the seats': NPC Versus, the player's seat 0) */
static void run_replay(const car_state *c, float dt) {
  const int seats = G.local_phase != 0;
  run_step(0, seats ? car_pack(G.local_pack[0]) : G.race_model, c->body, dt, 1, NULL);
  for (int i = 0; i < (seats ? G.local_n - 1 : CAR_RIVALS); ++i)
    if (c->rival_shown[i]) run_step(1 + i, seats ? car_pack(G.local_pack[1 + i]) : G.rival_model[i], c->rival_body[i], dt, 1, NULL);
}
#define run_pose(k) RUN[k].pose
#define run_is(model) ((model) && (model)->n_poses > 0)
#else
#define run_step(k, model, body, dt, hold, foot) ((void)0)
#define run_replay(c, dt) ((void)0)
#define run_pose(k) 0
#define run_is(model) 0
#endif

static void draw_race_cars(const car_state *c, const mat4 *vp, const float *eye_pos, int pass, int movie, int own,
                           float far, render_params *rp) {
  const car_lab_cfg *lab = car_lab_get();
  float own_s = lab->active ? lab->car_scale : 1.0f;
  float oth_s = lab->active ? lab->traffic_scale : 1.0f;
  mat4 car_m;
  memcpy(car_m.m, c->body, sizeof car_m.m);
  float eye_car[3];
  eye_in(&car_m, eye_pos, eye_car);
  /* every car's EnvMapTexture is the same one in the arcade (the screen): the rivals' and the traffic's windows reflect it as the player's do
   * (the last frame's copy: it is taken after them, below) */
  rp->over = 0;
  rp->over_glass = G.over_drawn ? OVER_AMOUNT : 0.0f;
  for (int i = 0; i < CAR_RIVALS; ++i) {
    wpk_scene *model = movie ? G.movie_model[i] : G.rival_model[i];
    if (!c->rival_shown[i] || !model) continue;
    mat4 m;
    memcpy(m.m, c->rival_body[i], sizeof m.m);
    float eye[3];
    eye_in(&m, eye_pos, eye);
    wpk_paint(model, movie ? G.movie_paint[i] : G.rival_paint[i]);
    rp->wheels = (const float (*)[16])c->rival_tyre[i];
    rp->wheel_rot = c->rival_tyre_rot[i];
    rp->braking = c->rival_brake[i];
    rp->pose = movie ? 0 : run_pose(1 + i);
    if (!movie && G.dressed) {
      /* a versus' other car: dressed up as its player's */
      const vs_dress_t *d = &G.rival_dress[i];
      int pack = G.rival_pack[i];
      wpk_scene *aero = d->aero ? menu_aero(pack, d->aero) : NULL;
      if (aero) wpk_paint(aero, G.rival_paint[i]), wpk_share_sync(aero), model = aero; /* (a kit with textures of its own is painted itself) */
      int body = aero ? d->aero : 0;
      rp->mirror = d->mirror, rp->wing = d->wing, rp->bonnet = d->bonnet;
      tuned_parts(pack, G.rival_tune[i][0], G.rival_tune[i][1], rp); /* (its tune's exhaust, roll cage, lowering and the Celsior's parts, as its own screen shows them) */
      rp->cage = d->cage;
      rp->wheel_custom = wheel_on(d->wheel);
      const char *page1 = "";
      uint32_t vt = vinyl_tex(pack, body, G.rival_paint[i], d->vinyl, d->bonnet, &page1, aero), vold = 0;
      int vi = vinyl_on(model, vt, page1, &vold);
      if (oth_s != 1.0f) lab_scale_mat(&m, oth_s);
      wpk_draw(model, vp, &m, eye, pass, rp);
      vinyl_off(model, vi, vold);
      draw_wheels(d->wheel, pack, body, vp, &m, eye, pass, rp);
      rp->mirror = rp->wing = rp->bonnet = rp->wheel_custom = rp->body_y = rp->muffler = rp->rollbar = rp->emblem = rp->glass = rp->cleartail = 0;
      rp->cage = 0;
    } else {
      if (oth_s != 1.0f) lab_scale_mat(&m, oth_s);
      wpk_draw(model, vp, &m, eye, pass, rp);
    }
    rp->pose = 0;
    rp->wheels = NULL;
  }
  for (int i = 0; i < c->n_traffic; ++i) {
    const car_traffic *t = &c->traffic[i];
    mat4 m;
    memcpy(m.m, t->body, sizeof m.m);
    if (far > 0.0f && !near_eye(m.m, eye_pos, far)) continue;
    float eye[3];
    eye_in(&m, eye_pos, eye);
    if (oth_s != 1.0f) lab_scale_mat(&m, oth_s);
    if (G.traffic[t->model].n_batch) wpk_draw(&G.traffic[t->model], vp, &m, eye, pass, rp);
  }
  for (int i = 0; i < c->n_oncomer; ++i) { /* the oncoming lane's cars: the traffic's models (clOnComerCarManager loads the same data/othercar/LOD_*) */
    const car_traffic *t = &c->oncomer[i];
    mat4 m;
    memcpy(m.m, t->body, sizeof m.m);
    if (far > 0.0f && !near_eye(m.m, eye_pos, far)) continue;
    float eye[3];
    eye_in(&m, eye_pos, eye);
    if (oth_s != 1.0f) lab_scale_mat(&m, oth_s);
    if (G.traffic[t->model].n_batch) wpk_draw(&G.traffic[t->model], vp, &m, eye, pass, rp);
  }
  const float glass_was = rp->over_glass;
  rp->over_glass = 0; /* (no car window reflection on a glow) */
  for (int i = 0; i < c->n_oncomer; ++i) { /* the oncoming cars' headlights (stagefx_lamp: clOnComerCarManager's car_frontlight2, SRC_ALPHA, ONE) */
    const car_traffic *t = &c->oncomer[i];
    if (far > 0.0f && !near_eye(t->body, eye_pos, far)) continue;
    float tb[16];
    const float *t_body = t->body;
    if (oth_s != 1.0f) { lab_scale_body(t->body, oth_s, tb); t_body = tb; }
    for (int side = 0; side < 2; ++side) {
      mat4 m;
      const wpk_scene *s = stagefx_lamp(t->model, side, t_body, t->lamp * oth_s, m.m);
      if (!s) continue;
      float eye[3];
      eye_in(&m, eye_pos, eye);
      wpk_draw(s, vp, &m, eye, pass, rp);
    }
  }
  { /* MT3DX_LAMPTEST=<size> (a test): the oncoming cars' headlights on the player's car turned round (facing the chase camera), its NZE121 places */
    static float test = -1.0f;
    if (test < 0.0f) test = getenv("MT3DX_LAMPTEST") ? (float)atof(getenv("MT3DX_LAMPTEST")) : 0.0f;
    float back[16];
    memcpy(back, c->body, sizeof back);
    for (int j = 0; j < 3; ++j) back[j] = -back[j], back[8 + j] = -back[8 + j];
    for (int side = 0; test > 0.0f && side < 2; ++side) {
      mat4 m;
      const wpk_scene *s = stagefx_lamp(0, side, back, test, m.m);
      if (!s) continue;
      float eye[3];
      eye_in(&m, eye_pos, eye);
      wpk_draw(s, vp, &m, eye, pass, rp);
    }
  }
  rp->over_glass = glass_was;
  { /* what goes by along its route (stagefx.c: the planes, trains, airships, boats): scenery, so no car window reflection; blended between steps as the cars are */
    const float glass = rp->over_glass, t = G.interp ? G.interp_alpha : 1.0f, long_range = rp->range[WPK_LONG];
    rp->over_glass = 0;
    rp->range[WPK_LONG] = 1e9f; /* (the arcade links them into the race view (clRenderViewManager::link(2, ..)): only the camera's far plane cuts them) */
    for (int i = 0; i < stagefx_count(); ++i) {
      mat4 m;
      const wpk_scene *s;
      if (!stagefx_shown(i, t, m.m, &s)) continue;
      { /* MT3DX_STAGEFX_PIN=<i>[:<k>] (a test): object i ahead of the player's car, k (default 8) times the camera's distance, its own size and turn */
        static int pin = -2;
        static float k = 8.0f;
        if (pin == -2) {
          const char *e = getenv("MT3DX_STAGEFX_PIN");
          pin = e ? atoi(e) : -1;
          if (e && strchr(e, ':')) k = (float)atof(strchr(e, ':') + 1);
        }
        if (i == pin) {
          const float dx = c->body[12] - eye_pos[0], dz = c->body[14] - eye_pos[2], d = sqrtf(dx * dx + dz * dz) + 1e-6f;
          m.m[12] = c->body[12] + dx * k, m.m[13] = c->body[13] + d * k * 0.3f, m.m[14] = c->body[14] + dz * k;
        }
      }
      { /* MT3DX_STAGEFX_LOG: where it is from the eye, every 2 s */
        static int dbg = -1, n;
        if (dbg < 0) dbg = getenv("MT3DX_STAGEFX_LOG") != NULL;
        if (dbg && pass == 0 && (n++ % 240) == 0)
          fprintf(stderr, "stagefx: %d at %.0f %.0f %.0f, eye %.0f %.0f %.0f\n", i, m.m[12], m.m[13], m.m[14], eye_pos[0], eye_pos[1], eye_pos[2]);
      }
      float eye[3];
      eye_in(&m, eye_pos, eye);
      wpk_draw(s, vp, &m, eye, pass, rp);
    }
    rp->over_glass = glass;
    rp->range[WPK_LONG] = long_range;
  }
  rp->over_glass = 0;
  /* the cars' environment map is the frame itself, as it stands before the player's own car (the arcade's upper-screen comment: "or it would see
   * itself"): the street, the rivals, the traffic; the own car then reads it. (With render_hq it is the last frame, render_blur_begin.) */
  if (own && pass == 0) G.over_drawn = !G.no_over && G.local_phase == 0 && G.menu.over_on && (CAM_CHASE() || movie) && render_screen_env(G.scene_w, G.scene_h);
  if (own) {
    float range = rp->range[WPK_GROUND];
    rp->range[WPK_GROUND] = 1e9f;
    wpk_paint(G.race_model, chosen_color()->paint); /* a rival may share the model */
    rp->wheels = (const float (*)[16])c->tyre;
    rp->wheel_rot = c->tyre_rot;
    rp->braking = c->brake;
    if (G.aero_set) wpk_paint(&G.aero, chosen_color()->paint), wpk_share_sync(&G.aero); /* (a kit with textures of its own is painted itself: the Savanna's C) */
    rp->mirror = G.menu.mirror[G.menu.maker][menu_slot(&G.menu)];
    rp->wing = G.menu.wing[G.menu.maker][menu_slot(&G.menu)];
    rp->bonnet = G.menu.bonnet[G.menu.maker][menu_slot(&G.menu)];
    if (pack_no_bodyparts(G.race_pack)) rp->mirror = rp->wing = rp->bonnet = 0;
    {
      int pw, hd;
      menu_tune(&G.menu, &pw, &hd);
      tuned_parts(G.race_pack, pw, hd, rp);
    }
    rp->cage = G.menu.cage[G.menu.maker][menu_slot(&G.menu)];
    if (getenv("MT3DX_CAGE")) rp->cage = atoi(getenv("MT3DX_CAGE")) % MENU_CAGE_COLORS; /* (test: this roll cage colour on the player's car) */
    int wheel = G.menu.wheel[G.menu.maker][menu_slot(&G.menu)];
    rp->wheel_custom = wheel_on(wheel);
    rp->over = rp->over_glass = G.over_drawn ? OVER_AMOUNT : 0.0f;
    {
      const char *page1 = "";
      wpk_scene *cs = G.aero_set ? &G.aero : G.race_model;
      uint32_t vt = vinyl_tex(G.race_pack, G.aero_set, chosen_color()->paint, pack_no_bodyparts(G.race_pack) ? 0 : G.menu.vinyl[G.menu.maker][menu_slot(&G.menu)],
                              rp->bonnet, &page1, G.aero_set ? &G.aero : NULL), vold = 0;
      int vi = vinyl_on(cs, vt, page1, &vold);
      uint32_t lold = 0;
      const int li = livery_on(cs, G.race_pack, G.aero_set, chosen_color()->paint, pack_no_bodyparts(G.race_pack) ? 0 : G.menu.vinyl[G.menu.maker][menu_slot(&G.menu)],
                               G.menu.livery[G.menu.maker][menu_slot(&G.menu)], 0, 0, &lold);
      mat4 own_m = car_m;
      if (own_s != 1.0f) lab_scale_mat(&own_m, own_s);
      rp->pose = movie ? 0 : run_pose(0);
      wpk_draw(cs, vp, &own_m, eye_car, pass, rp);
      rp->pose = 0;
      vinyl_off(cs, li, lold);
      vinyl_off(cs, vi, vold);
    }
    {
      mat4 own_m = car_m;
      if (own_s != 1.0f) lab_scale_mat(&own_m, own_s);
      draw_wheels(wheel, G.race_pack, G.aero_set, vp, &own_m, eye_car, pass, rp);
    }
    rp->over = rp->over_glass = 0;
    /* the rivals' and the traffic's cars: stock */
    rp->mirror = rp->wing = rp->bonnet = rp->wheel_custom = rp->body_y = rp->muffler = rp->rollbar = rp->emblem = rp->glass = rp->cleartail = 0;
    rp->cage = 0;
    rp->wheels = NULL;
    rp->range[WPK_GROUND] = range;
  }
}

/* The back mirror (clBackMirror, clGraphicFrame's traverse and drawHigh): clRaceThread::yield
 * shows it while the camera looks from the roof (the play view 0: CSeq::GetInfoMirrorCamera),
 * outside the 10-in-a-row and before the goal (play state 8), its own scene drawn into a
 * 200x72 target at the camera's fov across it, then put at x 220..420, 15..87 down the
 * arcade's 640x480, flipped left to right. The OPTION screen turns it off (the port's).
 * The arcade's scene is the lua's BackmirrorModel (the ground only) to 50 m (far 500) on a
 * pale clear colour, which showed as holes where the tunnels' roofs and the walls past 50 m
 * were: the port's draws the sky box, the ground to BM_FAR and the buildings
 * beside it to BM_SHORT (the harness's morning C1: 67 draws, 20k triangles; the far ones 80,
 * 24k), fading into the fog's colour from BM_FOG on. */
#define BM_X 220.0f
#define BM_Y 15.0f
#define BM_W 200.0f
#define BM_H 72.0f
#define BM_FAR 1000.0f
#define BM_SHORT 600.0f
#define BM_FOG 300.0f
static void draw_backmirror(const car_state *c, int movie) {
  G.bm_shown = G.bm_draws = G.bm_tris = 0;
  G.bm_ms = 0;
  if (movie || !c->mirror || G.n_ten || !G.menu.bm_on || G.phone || c->race.play_state >= 7 || getenv("WMMT_NO_BM")) return;
  double t0 = now_ms();
  float k = (float)G.fb_h / 480.0f;
  int w = (int)(BM_W * k + 0.5f), h = (int)(BM_H * k + 0.5f);
  if (render_backmirror_begin(w, h, G.rp.fog_color)) return;
  float aspect = BM_W / BM_H;
  float fovy = 2.0f * atanf(tanf(c->mirror_fov * 0.5f) / aspect);
  mat4 view;
  memcpy(view.m, c->mirror_view, sizeof view.m);
  /* MIRROR DISTANCE (issue 83): the ranges below times 3, or the view ahead's own (DRAW DISTANCE's, and its fog) */
  float far_ground = BM_FAR, far_short = BM_SHORT, fog_near = BM_FOG, fog_far = BM_FAR;
  if (G.menu.bm_far == MENU_BM_FAR) far_ground *= 3.0f, far_short *= 3.0f, fog_near *= 3.0f, fog_far *= 3.0f;
  else if (G.menu.bm_far == MENU_BM_FULL) {
    far_ground = G.rp.range[WPK_GROUND], far_short = G.rp.range[WPK_SHORT];
    fog_near = G.rp.fog_near, fog_far = G.rp.fog_far;
  }
  const float far_long = G.menu.bm_far == MENU_BM_FULL ? G.rp.range[WPK_LONG] : far_short;
  float far_all = far_ground > far_short ? far_ground : far_short;
  if (far_long > far_all) far_all = far_long;
  mat4 vp = mat4_mul(mat4_perspective(fovy, aspect, c->mirror_near, far_all), view);
  float eye[3];
  const float *V = c->mirror_view;
  for (int j = 0; j < 3; j++) eye[j] = -(V[12] * V[4 * j] + V[13] * V[4 * j + 1] + V[14] * V[4 * j + 2]);
  render_params rp = G.rp;
  rp.range[WPK_GROUND] = far_ground;
  rp.range[WPK_SHORT] = far_short;
  /* the big structures too (a bridge's deck and towers are the map's long batches: the car on
   * a bridge saw itself over nothing), to the buildings' range (FULL: the view's own) */
  rp.range[WPK_LONG] = far_long;
  rp.fog_near = fog_near;
  rp.fog_far = fog_far;
  rp.object_visible = NULL;
  rp.n_objects = 0;
  rp.draws = rp.triangles = rp.new_chunks = 0;
  /* the sky box, as the race's (no fog, behind everything) */
  wpk_scene *sky = &G.sky[G.track_zone];
  if (sky->n_batch) {
    mat4 sky_vp = mat4_mul(mat4_perspective(fovy, aspect, 100.0f, 600000.0f), view);
    mat4 sky_m = mat4_identity();
    sky_m.m[12] = eye[0];
    sky_m.m[13] = eye[1] - SKY_DROP;
    sky_m.m[14] = eye[2];
    const float sky_eye[3] = { 0, SKY_DROP, 0 };
    render_params sky_rp = { .fog_far = 2e9f, .fog_near = 1e9f, .range = { 1e9f, 1e9f, 1e9f } };
    render_begin(&sky_rp);
    for (int pass = 0; pass < WPK_PASSES; ++pass) {
      render_blend_pass(pass == WPK_BLEND);
      wpk_draw(sky, &sky_vp, &sky_m, sky_eye, pass, &sky_rp);
    }
    render_blend_pass(0); /* (depth writes on: the clear keeps to the mask) */
    glClear(GL_DEPTH_BUFFER_BIT);
    rp.draws += sky_rp.draws;
    rp.triangles += sky_rp.triangles;
  }
  set_car_light(&rp, &CAR_LIGHT[G.track_city][G.track_zone], &view);
  render_begin(&rp);
  mat4 ident = mat4_identity();
  for (int pass = 0; pass < WPK_PASSES; ++pass) {
    render_blend_pass(pass == WPK_BLEND);
    wpk_draw(G.fr_custom_map ? &G.fr_track : &G.track, &vp, &ident, eye, pass, &rp);
    /* not the player's own car: its body, wing or roof parts filled the view from the arcade's
     * mirror camera (a HIACE, an aero kit) */
    draw_race_cars(c, &vp, eye, pass, 0, 0, far_ground, &rp);
  }
  render_blend_pass(0);
  render_backmirror_end();
  G.bm_shown = 1;
  G.bm_draws = rp.draws;
  G.bm_tris = rp.triangles;
  G.bm_ms = now_ms() - t0;
}

/* the player's car's and the traffic's shadows, onto what the opaque passes drew */
static void draw_shadows(const mat4 *vp, const mat4 *car_m) {
  const wpk_scene *s[2 + CAR_TRAFFIC];
  mat4 mvp[1 + CAR_RIVALS + CAR_TRAFFIC];
  int n = 0;
  const car_state *c = &G.car;
  const car_lab_cfg *lab = car_lab_get();
  float own_s = lab->active ? lab->car_scale : 1.0f;
  float oth_s = lab->active ? lab->traffic_scale : 1.0f;
  if (CAM_CHASE() && G.race_model) {
    s[n] = G.aero_set ? &G.aero : G.race_model;
    shadow_of_scaled(vp, car_m->m, own_s, &mvp[n++]);
  }
  for (int i = 0; i < CAR_RIVALS; ++i)
    if (c->rival_shown[i] && G.rival_model[i]) {
      s[n] = G.rival_model[i];
      shadow_of_scaled(vp, c->rival_body[i], oth_s, &mvp[n++]);
    }
  for (int i = 0; i < c->n_traffic && n < 1 + CAR_RIVALS + CAR_TRAFFIC; ++i) {
    const car_traffic *t = &c->traffic[i];
    if (!G.traffic[t->model].n_batch) continue;
    s[n] = &G.traffic[t->model];
    shadow_of_scaled(vp, t->body, oth_s, &mvp[n++]);
  }
  render_shadows(s, mvp, n, &G.rp);
}

/* a point in a model's local frame (its matrix a rotation and a translation) */
static void eye_in(const mat4 *m, const float *p, float *out) {
  float r[3] = { p[0] - m->m[12], p[1] - m->m[13], p[2] - m->m[14] };
  for (int j = 0; j < 3; ++j) out[j] = r[0] * m->m[4 * j] + r[1] * m->m[4 * j + 1] + r[2] * m->m[4 * j + 2];
}

/* The arcade frames to run for this display frame (dt: the time since the last). A 60 Hz display runs one a vsync (dt rounded: the vsyncs that went
 * by, so a late frame catches up and an early timestamp does not hitch); a faster one (a 90 or 120 Hz phone) would run the game too fast at one a frame,
 * so there the time goes into an accumulator and a frame in 2 (or so) runs none. `fast_display` says which, for the callers that must not force a step. */
static int fast_display;
static float disp_dt = 1.0f / 60.0f; /* the display frames' average length, s */
static int arcade_steps(float dt) {
  static float acc, over; /* (over: the frames' time the rounding below has not given, less what it gave too much) */
  float avg = disp_dt; /* (app_frame keeps it, menus' frames too) */
  fast_display = avg < 0.9f / 60.0f;
  if (!fast_display) {
    acc = 0;
    /* Rounded one by one, frames of uneven lengths ran the game fast: 8 and 25 ms in turn (a 120 Hz screen) are 1 and 2 steps, three where two went by, and
     * frames at 64 a second one each (issue 102). The error is kept, and a step left out once it is most of one. It leaks away, so a screen a
     * little off 60 Hz (the Pi's 59.92) never has a step moved for it. */
    int r = (int)(dt * 60.0f + 0.5f);
    if (r < 1) r = 1; /* (as the callers have it: counted here) */
    over = over * 0.98f + dt * 60.0f - (float)r;
    if (over > 0.5f) over = 0.5f; /* (too slow is the frame rate's own: no catching up here) */
    if (over < -0.95f) r--, over += 1.0f, fast_display = 1; /* (a frame of none is meant: the callers do not force one) */
    return r;
  }
  over = 0;
  acc += dt * 60.0f;
  int n = (int)(acc + 0.15f);
  acc -= (float)n;
  return n;
}

/* ---- Smooth motion (the poses it blends: pose.h). The arcade's physics step 60 times a second, and a display of another rate (120 Hz, a 59.7 Hz phone, a versus client
 * held to a host's clock) showed the steps unevenly; with smooth motion the steps run on the clock's time and the poses drawn are blended between the last two steps. ---- */

static car_pose pose_prev, pose_real; /* the state before the last step; the real one while the blended one is drawn */
static int pose_prev_ok, pose_swapped;

static float display_hz; /* the screen's refresh as the platform knows it (0: not told, the frames' own rate is taken) */
static int force_smooth;
/* the frames' rate the menus' loading has its share of (load_step): 60, as the menus run at, on a faster screen too; the screen's own only where they are drawn at it (ANGLE with vsync) */
static float load_hz(void) { return force_smooth && !G.menu.no_vsync && display_hz > 61.0f && display_hz <= 360.0f ? display_hz : 60.0f; }
void app_display_hz(float hz) { display_hz = hz; }
void app_force_smooth(int on) { force_smooth = on; }

/* A menu frame's time for the menus' 60 Hz steps (issue 130). On a faster screen the frames' own lengths wobble around the refresh, and at 120 Hz two of them
 * land right on a step: the wobble gave runs of 1, 1, 0, 0 steps, the menus jittering. With vsync a frame is on the screen a whole number of refreshes,
 * one at least: so it counts as that many, a late one more, and the clock's time is kept by carrying the difference (a frame that waited behind a late one
 * started early but still shows a refresh later). The steps fall evenly then, 1, 0, 1, 0 at 120 Hz. Without vsync the frames keep their own time. */
static float menu_dt(float dt) {
  static float over;
  if (display_hz < 65.0f || G.menu.no_vsync || dt > 0.1f || dt <= 0.0f) {
    over = 0;
    return dt;
  }
  const float p = 1.0f / display_hz;
  over = over * 0.98f + dt - p; /* (it leaks away: a screen a hair off its stated rate never has a refresh added or left out for it) */
  int n = 1;
  while (over > p * 0.5f && n < 8) n++, over -= p;
  return (float)n * p;
}

/* whether this race is drawn smooth: asked for (MT3DX_INTERP=1 or 0 to force), else on a display that is not 60 Hz (a 120 Hz one, a 90 Hz one) and in a versus
 * (where the machines' clocks are held together and the corrections must not show) */
static int want_smooth(void) {
  static int env = -2;
  if (env == -2) env = getenv("MT3DX_INTERP") ? atoi(getenv("MT3DX_INTERP")) : -1;
  if (env >= 0) return env;
  if (!G.menu.smooth_on) return 0; /* (OPTIONS > DISPLAY > MOTION INTERPOLATION off: the arcade's own 60 Hz game, whatever the screen and the player) */
  if (force_smooth) return 1; /* (a player that cannot show a 60 Hz game on a faster screen: ANGLE's swap interval 2 gave 37 fps) */
  float hz = display_hz > 0 ? display_hz : disp_dt > 0 ? 1.0f / disp_dt : 60.0f; /* (the PC player shows the menus at 60 on a 120 Hz screen: the screen's own rate counts) */
  return fabsf(hz - 60.0f) > 3.0f || G.vs_race;
}

/* the cars of a local race coming in are drawn between their 60 steps a second too (vslist.h) */
static int local_load_smooth(void) { return G.local_phase == 6 && G.local_load.screen == MENU_VS_MATCH && G.local_load.vs.match_lanes && want_smooth(); }
int app_smooth(void) { return G.interp || bench_free() || local_load_smooth(); }
/* a race run as the arcade's 60 Hz game (smooth motion off) */
int app_unsmooth_race(void) { return !G.in_menu && !G.interp; }

/* The time a frame moves the picture by. The frames' own lengths (the clock at each frame's start) are not when they were shown: a PC that queues frames starts several in
 * 7 ms, then waits, and the display shows them all one refresh apart; so the car moved by the clock's time went too slowly for those frames and then too fast. The display's
 * refresh is steady: a frame moves the picture by one refresh, or by as many as went by when it was late; the clock's time is kept for the long run by taking up the
 * difference a little at a time. */
static float frame_time(float dt) {
  static float f;
  if (G.race_frames == 0 || f <= 0.0f) f = dt;
  f += (dt - f) * 0.2f; /* (a filter, not a quantizer: the sum of the times stays the clock's, a frame's odd length is spread over the next few) */
  G.interp_use = f;
  return f;
}

/* ============================================================================
 * Local Split-Screen Multiplayer (2P-4P)
 * ============================================================================ */

static const float LOCAL_PCOL[4][3] = {
  { 1.0f, 0.25f, 0.25f }, { 0.25f, 0.58f, 1.0f }, { 0.25f, 0.88f, 0.38f }, { 1.0f, 0.82f, 0.20f }
};
static const int LOCAL_KM_VAL[8] = { 3, 5, 10, 15, 20, 30, 40, 50 };
static void local_km_set(void) {
  int km_idx = G.local_npc_mode ? G.menu.npc_km : G.menu.local_km;
  G.local_km = LOCAL_KM_VAL[km_idx >= 0 && km_idx < 8 ? km_idx : 1];
  if (test_env("BENCH_KM")) G.local_km = atoi(test_env("BENCH_KM"));
}


static float local_key_k(int rw, int rh, int n_players) {
  float v_edge = ((float)rw * 768.0f / (float)rh - 1024.0f) * 0.5f;
  float total_w = 1024.0f + 2.0f * v_edge;
  float k = total_w < 880.0f ? total_w / 820.0f : (n_players >= 3 ? 1.15f : 1.05f);
  if (k < 0.78f) k = 0.78f;
  if (k > 1.25f) k = 1.25f;
  return k;
}

/* the views on the screen: a car each, up to 4 of them; with more cars the players' alone (nobody plays: the first four's) */
static int local_views(void) {
  if (G.local_full_1p) return 1;
  if (G.local_n <= 4) return G.local_n;
  int n = 0;
  for (int p = 0; p < 4; ++p) n += !G.local_cpu[p];
  return n ? n : 4;
}

static void split_viewport_ex(int n, int p, int tabletop, int fb_w, int fb_h, int *vx, int *vy, int *vw, int *vh, int *rot_deg) {
  int hw = fb_w / 2, hh = fb_h / 2;
  *rot_deg = 0;
  if (n <= 2) {
    if (tabletop) {
      /* 2P Tabletop: side-by-side vertical face-to-face!
       * When the tablet/phone is rotated 90 deg portrait, 1P (right half, +90 CCW) is upright at the bottom
       * and 2P (left half, -90 CW) is inverted at the top, with both horizons meeting at the center divider. */
      if (p == 0) { *vx = hw; *vy = 0; *vw = fb_w - hw; *vh = fb_h; *rot_deg = 90; }
      else        { *vx = 0;  *vy = 0; *vw = hw;        *vh = fb_h; *rot_deg = -90; }
    } else {
      *vx = p == 0 ? 0 : hw;
      *vy = 0;
      *vw = p == 0 ? hw : fb_w - hw;
      *vh = fb_h;
    }
  } else if (n == 3) {
    if (tabletop) {
      /* 3P Tabletop: 1P & 2P upright on bottom row, 3P rotated 180 deg centered on top row */
      if (p == 0)      { *vx = 0;               *vy = 0;  *vw = hw;        *vh = hh;        *rot_deg = 0; }
      else if (p == 1) { *vx = hw;              *vy = 0;  *vw = fb_w - hw; *vh = hh;        *rot_deg = 0; }
      else             { *vx = (fb_w - hw) / 2; *vy = hh; *vw = hw;        *vh = fb_h - hh; *rot_deg = 180; }
    } else {
      if (p == 0)      { *vx = 0;               *vy = hh; *vw = hw;        *vh = fb_h - hh; }
      else if (p == 1) { *vx = hw;              *vy = hh; *vw = fb_w - hw; *vh = fb_h - hh; }
      else             { *vx = (fb_w - hw) / 2; *vy = 0;  *vw = hw;        *vh = hh; }
    }
  } else {
    if (tabletop) {
      /* 4P Tabletop: 1P & 2P upright on bottom row, 3P & 4P rotated 180 deg on top row */
      if (p == 0)      { *vx = 0;  *vy = 0;  *vw = hw;        *vh = hh;        *rot_deg = 0; }
      else if (p == 1) { *vx = hw; *vy = 0;  *vw = fb_w - hw; *vh = hh;        *rot_deg = 0; }
      else if (p == 2) { *vx = 0;  *vy = hh; *vw = hw;        *vh = fb_h - hh; *rot_deg = 180; }
      else             { *vx = hw; *vy = hh; *vw = fb_w - hw; *vh = fb_h - hh; *rot_deg = 180; }
    } else {
      if (p == 0)      { *vx = 0;  *vy = hh; *vw = hw;        *vh = fb_h - hh; }
      else if (p == 1) { *vx = hw; *vy = hh; *vw = fb_w - hw; *vh = fb_h - hh; }
      else if (p == 2) { *vx = 0;  *vy = 0;  *vw = hw;        *vh = hh; }
      else             { *vx = hw; *vy = 0;  *vw = fb_w - hw; *vh = hh; }
    }
  }
}

/* Per-seat offscreen FBOs for rotated Tabletop split-screen viewports (zero new shaders: reuses SIDES.prog).
 * Separate FBO per rotated seat avoids Vulkan read-after-write hazards within a single command buffer. */
#ifndef GL_DEPTH24_STENCIL8_LOCAL
#define GL_DEPTH24_STENCIL8_LOCAL 0x88F0
#endif
static struct { GLuint fbo, tex, ds; int w, h; } LOCAL_VP[8]; /* (4 on: the views' 3D at a smaller size) */

static int local_vp_begin(int seat, int rw, int rh) {
  if (seat < 0 || seat >= 8 || rw < 8 || rh < 8) return 0;
  if (!sides_ensure_prog()) return 0;
  if (LOCAL_VP[seat].w != rw || LOCAL_VP[seat].h != rh || !LOCAL_VP[seat].fbo) {
    if (!LOCAL_VP[seat].fbo) {
      glGenTextures(1, &LOCAL_VP[seat].tex);
      glGenRenderbuffers(1, &LOCAL_VP[seat].ds);
      glGenFramebuffers(1, &LOCAL_VP[seat].fbo);
    }
    glBindTexture(GL_TEXTURE_2D, LOCAL_VP[seat].tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rw, rh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindRenderbuffer(GL_RENDERBUFFER, LOCAL_VP[seat].ds);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8_LOCAL, rw, rh);
    glBindFramebuffer(GL_FRAMEBUFFER, LOCAL_VP[seat].fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, LOCAL_VP[seat].tex, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, LOCAL_VP[seat].ds);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, LOCAL_VP[seat].ds);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
      /* Fallback to 16-bit depth if DEPTH24_STENCIL8 is unsupported on a minimal GLES2 driver */
      glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0);
      glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, rw, rh);
      glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, LOCAL_VP[seat].ds);
      if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return 0;
      }
    }
    LOCAL_VP[seat].w = rw;
    LOCAL_VP[seat].h = rh;
  } else {
    glBindFramebuffer(GL_FRAMEBUFFER, LOCAL_VP[seat].fbo);
  }
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, rw, rh);
  return 1;
}

static void local_vp_blit(int seat, GLint screen_fb, int vx, int vy, int vw, int vh, int rot_deg) {
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)screen_fb);
  glViewport(vx, vy, vw, vh);
  glEnable(GL_SCISSOR_TEST);
  glScissor(vx, vy, vw, vh);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_BLEND);
  glUseProgram(SIDES.prog);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, LOCAL_VP[seat].tex);
  glUniform1i(SIDES.u_tex, 0);
  glUniform1f(SIDES.u_dy, 0.0f);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
  glEnableVertexAttribArray(0);
  glEnableVertexAttribArray(1);
  glEnableVertexAttribArray(2);
  /* Proper non-mirrored rotation UV mapping (offscreen FBO texture has GL bottom-left origin on both GL & vkgl) */
  float u_bl = 0, v_bl = 0, u_br = 1, v_br = 0, u_tl = 0, v_tl = 1, u_tr = 1, v_tr = 1;
  if (rot_deg == 180) {
    u_bl = 1; v_bl = 1; u_br = 0; v_br = 1; u_tl = 1; v_tl = 0; u_tr = 0; v_tr = 0;
  } else if (rot_deg == 90) {
    u_bl = 0; v_bl = 1; u_br = 0; v_br = 0; u_tl = 1; v_tl = 1; u_tr = 1; v_tr = 0;
  } else if (rot_deg == -90) {
    u_bl = 1; v_bl = 0; u_br = 1; v_br = 1; u_tl = 0; v_tl = 0; u_tr = 0; v_tr = 1;
  }
  const float q[20] = {
    -1.0f, -1.0f, u_bl, v_bl, 1.0f,
     1.0f, -1.0f, u_br, v_br, 1.0f,
    -1.0f,  1.0f, u_tl, v_tl, 1.0f,
     1.0f,  1.0f, u_tr, v_tr, 1.0f,
  };
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 20, q);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 20, q + 2);
  glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 20, q + 4);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glDisableVertexAttribArray(2);
  glDisableVertexAttribArray(1);
  glDisable(GL_SCISSOR_TEST);
}

static void local_link_send(const unsigned char *packet, int len, void *ctx) {
  int p = (int)(intptr_t)ctx;
  if (p >= 0 && p < CAR_VERSUS_MAX && len > 0 && len <= CAR_LINK_PACKET) {
    memcpy(G.local_pkt[p], packet, (size_t)len);
    G.local_pkt_ok[p] = 1;
  }
}

static void local_link_receive(void *ctx) {
  int me = (int)(intptr_t)ctx;
  for (int q = 0; q < G.local_n; ++q)
    if (q != me && G.local_pkt_ok[q])
      car_link_deliver(q, G.local_pkt[q], CAR_LINK_PACKET);
}

static void local_mp_exit(void) {
  int was_npc = G.local_npc_mode;
  freecam_close(&G.local_car[freecam_car()]);
  car_sim_free_extras();
  car_sim_select(0);
  car_set_ai_pilot(0);
  car_set_versus(0, NULL, 0, 0, 0, 0, NULL);
  hud_set_slot(0);
  hud_set_local_vs(0);
  hud_set_vs(NULL, 0, 0);
  haptic_reset_all();
  snd_quiet();
  for (int p = 1; p < CAR_VERSUS_MAX; ++p) snd_set_own(p, NULL); /* (up to 3 MB each) */
  local_ptr_clear();
  memset(G.local_kb, 0, sizeof G.local_kb);
  G.local_phase = 0;
  G.local_paused = 0;
  G.local_pause_by = 0;
  G.menu.pause.open = 0;
  G.local_npc_mode = 0;
  G.local_full_1p = 0;
  car_lab_reset();
  G.in_menu = 1;
  if (was_npc) menu_npc_vs_open(&G.menu);
  else menu_local_setup_open(&G.menu);
}

/* seat p's car is over the line: no longer heard */
static int local_silent(int p) {
  const car_race *r = &G.local_car[p].race;
  return G.local_menu[p].finish || (r->play_state == 2 && r->countdown <= 0.0f && r->remain <= 0.0f);
}
#ifndef FURA_LITE
/* A local race on one screen: the driven or followed car, and the three nearest others, each from where it is round the camera. Every car keeps a bank
 * of its own (local_race_start), so none has to change its sounds on the way. */
static void local_sounds(float dt) {
  const int me = freecam_car(), fc = freecam_active();
  const car_state *c = &G.local_car[me];
  float m[CAR_VERSUS_MAX], pan[CAR_VERSUS_MAX];
  snd_ear(fc ? fc_ear_view : c->cam_view, fc ? fc_ear_pos : c->cam_pos);
  snd_around(me);
  snd_car_mute(!fc && local_silent(0));
  for (int p = 0; p < G.local_n; ++p) m[p] = snd_from_ear(G.local_car[p].body + 12, &pan[p]);
  for (int p = 0; p < G.local_n; ++p) {
    int nearer = 0;
    for (int q = 0; q < G.local_n; ++q) nearer += q != me && q != p && !local_silent(q) && (m[q] < m[p] || (m[q] == m[p] && q < p));
    float gain = p == me ? (fc ? snd_level_at(m[p], 1) : 1.0f) : nearer < 3 ? snd_level_at(m[p], 0) : 0.0f;
    if (local_silent(p)) gain = 0.0f;
    snd_update_p(p, &G.local_car[p], &G.local_last_in[p], dt, p == me && !fc ? 0.0f : pan[p], gain);
  }
}
#endif

/* the race's rules as its setup page has them */
#ifndef FURA_LITE
static void local_team_up(int teams, int first_car, int apart) {
  unsigned char human[CAR_VERSUS_MAX];
  for (int p = 0; p < G.local_n; ++p) human[p] = !G.local_cpu[p] || (G.local_npc_mode && !p);
  G.local_teams = big_teams_ok(G.local_n, teams) ? teams : 0, G.local_first_car = first_car;
  big_deal_teams(G.local_n, G.local_teams, human, apart, G.local_team);
}
#endif
static void local_rules(void) {
#ifndef FURA_LITE
  const typeof(G.menu.crowd[0]) *c = &G.menu.crowd[G.local_npc_mode != 0];
  local_team_up(menu_teams(&G.menu, G.local_npc_mode != 0), c->first_car, c->apart);
  G.local_fixed = c->fixed, G.local_stock = c->stock;
#endif
}

/* Every seat's car: a human's car select, a CPU's car picked at random or (CPU CARS / RIVAL CARS: CHOOSE) its car select too, for 1P. NPC Versus'
 * seat 0 has its garage car already. */
static void local_seats_open(void) {
  const int npc = G.local_npc_mode, choose = !(npc ? G.menu.npc_cars : G.menu.local_cpu_cars);
  const int *level = npc ? G.menu.npc_diff : G.menu.local_ai_diff, *range = npc ? G.menu.npc_levels : G.menu.local_levels; /* (RANDOM and the range: another one for each race) */
  int humans = 0;
  for (int p = 0; p < G.local_n; ++p) humans += !G.local_cpu[p];
  unsigned rng = (unsigned)time(NULL) ^ 0xA531C793u ^ (unsigned)G.race_frames;
  unsigned char used[CARDB_MAKERS * CARDB_MAX_CARS] = { 0 };
  if (npc) {
    menu_state *m = &G.local_menu[0];
    m->local_done = 1;
    m->finish = m->finish_out = m->roll.on = 0; /* (NEW RACE: the last race's result stayed open and took every press) */
    if (G.menu.maker < CARDB_MAKERS) used[G.menu.maker * CARDB_MAX_CARS + G.menu.car] = 1;
  }
  for (int p = npc ? 1 : 0; p < G.local_n; ++p) {
    menu_state *m = &G.local_menu[p];
    menu_local_init_seat(m, p, G.local_n);
    G.local_cpu_diff[p] = big_level_rows(G.local_n, humans) ? ai_level_between(range[0], range[1], &rng) : ai_level(level[p], &rng);
    m->local_cpu = G.local_cpu[p];
    if (!G.local_cpu[p] || choose) continue; /* (a chosen car's tune: local_enter_tune) */
    ai_pick_car(p, G.local_cpu_diff[p], -1, npc ? 0 : -1, &rng, used, &m->maker, &m->car, &m->color, &G.local_power[p], &G.local_handling[p]);
    m->local_done = 1;
  }
  G.local_phase = 1;
}

/* everyone has chosen: the cars of the seats that took RANDOM, none that another has */
static void local_random_cars(void) {
  unsigned rng = (unsigned)time(NULL) ^ 0x6A09E667u ^ (unsigned)rand();
  unsigned char used[CARDB_MAKERS * CARDB_MAX_CARS] = { 0 };
  for (int p = 0; p < G.local_n; ++p) {
    const menu_state *m = &G.local_menu[p];
    if (!m->local_random && m->maker < CARDB_MAKERS) used[m->maker * CARDB_MAX_CARS + m->car] = 1;
  }
  for (int p = 0; p < G.local_n; ++p) {
    menu_state *m = &G.local_menu[p];
    int pw, hd;
    if (m->local_random) ai_pick_car(p, G.local_cpu_diff[p], -1, -1, &rng, used, &m->maker, &m->car, &m->color, &pw, &hd); /* (the tune: local_enter_tune) */
  }
}

/* BACK on seat p's maker select: 1P's own leaves; on a CPU's car, the car chosen before it opens again (none: leaves). Another player's does nothing. */
static void local_seat_back(int p) {
  G.local_menu[p].local_back_lobby = 0;
  if (p && !G.local_cpu[p]) return;
  const int first = !G.local_npc_mode ? 0 : 1;
  int q = p - 1;
  while (q > 0 && !G.local_cpu[q]) q--; /* (past the other players' to 1P's own) */
  if (q < first) local_mp_exit();
  else G.local_menu[q].local_done = 0;
}

/* BACK on 1P's course cards: the cars again, the last one 1P chose for a CPU, or else every player's own (none to choose: leaves) */
static void local_cars_again(void) {
  const int choose = !(G.local_npc_mode ? G.menu.npc_cars : G.menu.local_cpu_cars);
  int cpu = -1, human = -1;
  for (int p = G.local_npc_mode ? 1 : 0; p < G.local_n; ++p) {
    if (!G.local_cpu[p]) human = p;
    else if (choose) cpu = p;
  }
  if (cpu < 0 && human < 0) {
    local_mp_exit();
    return;
  }
  for (int p = 0; p < G.local_n; ++p) menu_local_cars(&G.local_menu[p], cpu >= 0 ? p != cpu : G.local_cpu[p]);
  G.local_phase = 1;
}

/* the area decided: its start is drawn now, so the roll after the reveal can stop on it (AREA_RAMP) */
static void local_area_set(int card, double revealed_at) {
  int a = menu_vs_card_area(card);
  if (a < 0 || a >= 8) a = 0;
  for (int p = 0; p < G.local_n; ++p) G.local_menu[p].vs.area_final = card;
  G.local_final_at = revealed_at;
  G.local_ramp = AREA_RAMP[a][0] + rand() % AREA_RAMP[a][1];
  fprintf(stderr, "local mp: area card %d, start %d (%s)\n", card, G.local_ramp, menu_vs_ramp_name(G.local_ramp));
}

static void local_enter_map(void) {
  G.local_phase = 2;
  G.local_area_at = now_ms() * 1e-3;
  G.local_final_at = 0;
  const int random = G.local_npc_mode ? G.menu.npc_course : G.menu.local_course;
  int any_human = 0;
  for (int p = 0; p < G.local_n; ++p) any_human |= !G.local_cpu[p];
  for (int p = 0; p < G.local_n; ++p) {
    menu_local_enter_map(&G.local_menu[p], p, G.local_n);
    /* Every CPU votes Omakase (Random), so the humans decide the course; with no humans 1P votes on seat 0's screen */
    if (G.local_cpu[p] && (any_human || p)) {
      G.local_menu[p].vs.voted = 2;
      G.local_menu[p].vs.vote = 0;
    }
  }
  if (random) local_area_set(menu_vs_random_card(), now_ms() * 1e-3 - VS_REVEAL); /* (COURSE: RANDOM, straight to the start roll) */
}

/* NPC Versus: the rivals' tunes after the player's, once that one is decided */
static void npc_tunes(int base) {
  unsigned rng = (unsigned)time(NULL) ^ 0x7F4A7C15u;
  for (int p = 1; p < G.local_n; ++p) {
    int mk, ci, col;
    ai_pick_car(p, G.local_cpu_diff[p], G.local_ramp, base, &rng, NULL, &mk, &ci, &col, &G.local_power[p], &G.local_handling[p]);
  }
}

static void local_enter_tune(void) {
  G.local_phase = 3;
  int any_human = 0;
  for (int p = 0; p < G.local_n; ++p) any_human |= !G.local_cpu[p];
  G.local_cpu_tune_t = any_human ? 0 : 180; /* 3 s tuning showcase in All-CPU mode (skippable with OK) */
  unsigned rng = (unsigned)time(NULL) ^ 0x3C6EF372u;
  for (int p = 0; p < G.local_n; ++p) {
    G.local_menu[p].course = G.local_course;
    if (G.local_cpu[p]) {
      /* Compute difficulty-ranged & course-aware power/handling while keeping chosen car/color */
      int dmk, dci, dcol, pw, hd;
      ai_pick_car(p, G.local_cpu_diff[p], G.local_ramp, G.local_npc_mode ? 0 : -1, &rng, NULL, &dmk, &dci, &dcol, &pw, &hd);
      G.local_power[p] = pw;
      G.local_handling[p] = hd;
      /* Populate menu_state tune arrays so MENU_SETTING displays the CPU's exact Power/Handling bars & HP! */
      menu_local_enter_tune(&G.local_menu[p]);
      int mk = G.local_menu[p].maker, sl = menu_slot(&G.local_menu[p]);
      int full = (pw + hd >= CAR_TUNE_TOTAL);
      G.local_menu[p].tune_full[mk][sl] = (signed char)(full ? 1 : 0);
      G.local_menu[p].tune_power[mk][sl] = (signed char)pw;
      G.local_menu[p].st_power[mk][sl] = (signed char)pw;
      G.local_menu[p].st_handling[mk][sl] = (signed char)hd;
      G.local_menu[p].vs.tuning = 1;
      G.local_menu[p].vs.tuned = any_human ? 1 : 0; /* human present: don't wait on CPUs; All-CPU: showcase tuning */
      G.local_menu[p].vs.tune_timer = any_human ? 15 * 60 : 3 * 60;
    } else if (G.local_npc_mode && p == 0) {
      /* Preserve P1's real Single-Player garage car tune state (stock, story, or full tune!) */
      G.local_menu[0].vs.tuning = 1;
      G.local_menu[0].vs.tuned = 0;
      G.local_menu[0].vs.tune_timer = 15 * 60;
      menu_vs_tune_open(&G.local_menu[0]);
      G.local_menu[0].bars = 0;
    } else {
      menu_local_enter_tune(&G.local_menu[p]);
    }
  }
}

/* the steering's options, for the race's one car or each seat's */
static void steer_options(void) {
  car_set_filter(G.menu.filter_on, G.menu.filter_smooth, G.menu.filter_counter);
  car_set_button_steer(G.menu.btn_steer);
  car_set_touch_steer(G.menu.touch_speed, G.menu.touch_curve);
  { /* STEERING AUTO-CENTER: none while the steering is bound to a wheel (the joystick layer's axes) */
    const bind_axis *sa = bind_axis_get(BA_STEER);
    car_set_auto_center(sa && sa->axis >= AXIS_W0 ? 0 : getenv("MT3DX_AUTOCENTER") ? atoi(getenv("MT3DX_AUTOCENTER")) : G.menu.auto_center); /* (test: MT3DX_AUTOCENTER=n) */
  }
}

static const cardb_color *local_color(int p) {
  const menu_state *m = &G.local_menu[p];
  const cardb_car *car = &CARDB_CARS[m->maker][m->car];
  return &car->colors[m->color >= 0 && m->color < car->ncolors ? m->color : 0];
}

static int local_parts_step(int now);
static void local_race_start(void) {
  load_pause();
  int city = car_course_city(G.local_course);
  if (track_use(city, G.local_zone) != 0) {
    G.local_zone = 0;
    track_open(CAR_TOKYO, 0);
  }
  while (G.track_old.n_batch || G.track_old.n_tex) wpk_free_step(&G.track_old, 1u << 30);
  freecam_close(&G.local_car[freecam_car()]); /* (a spectator's RESTART) */
  if (!G.track_ready) track_set(wpk_upload(&G.track, (size_t)-1));

  car_cutin_stop(), hud_story_cut_file(NULL); /* (a story race left in the middle of a line) */
  hud_options(!G.local_full_1p); /* (the player's steering and key layout: without a race of one's own before, they are not set yet) */

  /* Gather each player's car, paint, and tune (difficulty-scaled for CPUs, real garage tune for NPC Versus P1). */
  const cardb_color *cols[CAR_VERSUS_MAX];
  car_spec specs[CAR_VERSUS_MAX];
  static unsigned ai_race_seq = 0;
  unsigned seed = (unsigned)time(NULL) ^ (++ai_race_seq * 0x9E3779B1u) ^ 0x5A3D1234u;
  if (bench_on()) seed = BENCH_SEED;
  if (test_env("BENCH_SEED")) seed = (unsigned)atoi(test_env("BENCH_SEED")) * 0x9E3779B1u; /* test: the same race again */
  for (int p = 0; p < G.local_n; ++p) {
    const menu_state *m = &G.local_menu[p];
    const cardb_car *car = &CARDB_CARS[m->maker][m->car];
    cols[p] = local_color(p);
    int pw = 17, hd = 17;
    if (G.local_cpu[p]) {
      pw = G.local_power[p];
      hd = G.local_handling[p];
      ai_reset(&G.local_ai[p], p, G.local_cpu_diff[p], seed + (unsigned)p * 97u);
    } else {
      menu_tune(m, &pw, &hd);
      G.local_power[p] = pw;
      G.local_handling[p] = hd;
      if (tr_on()) ai_reset(&G.local_ai[p], p, AI_HARD, seed + (unsigned)p * 97u);
    }
    G.local_pack[p] = cols[p]->pack;
    G.local_paint[p] = cols[p]->paint;
    G.local_hp[p] = car_tune_hp(car->hp, pw);
    G.local_cam[p] = G.menu.default_cam % CAM_CYCLE_COUNT;
    G.local_kb[p] = 0;
    hud_init(&G.local_hud[p], G.hud.screen_w, G.hud.screen_h);
    G.local_hud[p].steer_mode = (!G.local_full_1p && G.hud.steer_mode == HUD_STEER_GYRO) ? HUD_STEER_KEYS : G.hud.steer_mode;
    G.local_hud[p].gyro = G.local_hud[p].steer_mode == HUD_STEER_GYRO;
    G.local_hud[p].full = G.hud.full;
    G.local_hud[p].key_alpha = G.hud.key_alpha;
    G.local_hud[p].slide = G.hud.slide;
    G.local_hud[p].center_tach = G.hud.center_tach;
    G.local_hud[p].hide_touch_keys = G.local_cpu[p] != 0;
    G.local_hud[p].hide_pause_key = (!G.local_full_1p && G.menu.local_tabletop) ? 1 : 0;
    G.local_hud[p].auto_gas = (G.menu.local_auto_gas && !G.local_cpu[p]) ? 1 : 0;
    G.local_hud[p].local_split = G.local_full_1p ? 0 : 1;
    pack_load_now(cols[p]->pack, cols[p]->paint != 0);
    memset(&specs[p], 0, sizeof specs[p]);
    specs[p].type = (unsigned)cols[p]->type;
    specs[p].gears = cols[p]->gears;
    specs[p].own_gears = G.menu.own_gears && !bench_on() ? cardlc_gears(cols[p]->pack) : 0;
    for (int j = 0; j < 6; ++j) specs[p].tyres[j] = CARDB_TYRES[cardb_base_pack(cols[p]->pack)][j];
    specs[p].spokes = (int)CARDB_TYRES[cardb_base_pack(cols[p]->pack)][6];
    specs[p].power = pw;
    specs[p].handling = hd;
  }
  G.local_parts_at = 0;
  local_parts_step(1); /* (what the loading page did not get to) */
  load_sync(NULL);

  /* Initialize all N physics instances on the shared ramp, distance, and seed via loopback link. */
  memset(G.local_pkt, 0, sizeof G.local_pkt);
  memset(G.local_pkt_ok, 0, sizeof G.local_pkt_ok);
  local_km_set();
  haptic_reset_all();
  effects_reset();
  if (G.menu.lab_active) menu_lab_apply(&G.menu);
  else car_lab_reset();

#ifndef FURA_LITE
  /* START ORDER: by chance, another one for each start; FIXED the seats', a team's cars together all the same */
  unsigned char grid[CAR_VERSUS_MAX];
  char places[3 * CAR_VERSUS_MAX + 1] = "";
  unsigned grid_rng = seed;
  for (int p = 0; p < CAR_VERSUS_MAX; ++p) grid[p] = (unsigned char)p;
  if (!G.local_fixed) big_grid(G.local_n, G.local_teams, G.local_team, &grid_rng, grid);
  else for (int p = 0; p < G.local_n; ++p) {
    grid[p] = 0;
    for (int q = 0; q < G.local_n; ++q) grid[p] += G.local_team[q] < G.local_team[p] || (G.local_team[q] == G.local_team[p] && q < p);
  }
  for (int p = 0; p < G.local_n; ++p) snprintf(places + strlen(places), sizeof places - strlen(places), " %d", grid[p] + 1);
#endif
  for (int p = 0; p < G.local_n; ++p) {
    car_sim_select(p);
    car_set_ai_pilot(0);
    car_link_car others[CAR_OTHERS];
    int no = 0;
    for (int q = 0; q < G.local_n; ++q) {
      if (q == p) continue;
      memset(&others[no], 0, sizeof others[no]);
      others[no].pcb = q;
      others[no].type = specs[q].type;
      for (int j = 0; j < 6; ++j) others[no].tyres[j] = specs[q].tyres[j];
      others[no].spokes = specs[q].spokes;
      others[no].power = specs[q].power;
      others[no].handling = specs[q].handling;
      no++;
    }
    car_link_io io = { local_link_send, local_link_receive, (void *)(intptr_t)p };
    car_set_ten(0, 0, NULL, 0);
    car_set_rivals(NULL, 0);
    car_set_ta_traffic(0);
    car_set_vs_traffic(1, 0); /* (not the last online game's rule) */
    car_set_timer_off(!G.menu.timer_on);
    car_set_go_all_out(!G.local_ai_boost); /* (VERSUS BOOST: the arcade's own help for the car behind) */
    car_set_versus(p, others, no, G.local_ramp, (float)G.local_km, seed, &io);
#ifndef FURA_LITE
    car_versus_grid(grid);
#endif
    if (car_start(&G.local_car[p], G.local_course, G.local_cpu[p] ? 0 : G.local_menu[p].manual, &specs[p]) != 0) {
      fprintf(stderr, "local mp: slot %d failed to start course %d\n", p, G.local_course);
      local_mp_exit();
      return;
    }
    car_view(CAM_CYCLE_VIEW[G.local_cam[p] % CAM_CYCLE_COUNT]);
    sync_hood_bounds(car_pack(G.local_pack[p]));
  }
  car_sim_select(0);

  /* Preload every active player's real arcade car meters into the 4-slot HUD meter cache
   * so both Full-Screen NPC Versus AND 2P-4P Split-Screen use the full original arcade HUD at 60 fps! */
  hud_set_course(G.local_course);
  hud_set_city(G.track_city);
  hud_set_story(1); /* hide Time Attack RECORD TIME / YOUR RECORD behind Versus rival boxes */
  hud_set_ten(-1);
  hud_set_free_drive(0);
  const int n_hud_slots = local_views();
  for (int p = 0; p < n_hud_slots; ++p) {
    hud_set_slot(p);
    hud_set_meter(G.local_npc_mode && p == 0 ? menu_meter(&G.menu) : 0);
    hud_set_car(G.local_pack[p], G.track_zone == 1);
    hud_warm(1024.0f, 768.0f, 2000);
  }
  hud_set_slot(0);
  hud_set_local_vs(1);
  hud_reset_alarms();
  junction_reset();
  for (int p = 0; p < G.local_n; ++p) G.local_menu[p].finish = 0;
  for (int id = 2625; id <= 2631; ++id) anm_warm_sprite(anm_sprite(id), 1);

  /* Fog, grading, audio, and BGM setup */
  int z = G.track_zone;
  G.rp.fog_far = FOG[G.track_city][z].far;
  G.rp.fog_near = FOG[G.track_city][z].near;
  if (G.menu.fog_lv == MENU_FOG_LIGHT) G.rp.fog_far *= 2.0f, G.rp.fog_near *= 2.0f;
  else if (G.menu.fog_lv == MENU_FOG_OFF) G.rp.fog_far = 2e9f, G.rp.fog_near = 1e9f;
  memcpy(G.rp.fog_color, FOG[G.track_city][z].color, sizeof G.rp.fog_color);
  memcpy(G.rp.grade, MAP_GRADE[G.track_city][z], sizeof G.rp.grade);
  G.rp.wet = 0.0f;
  const int s = G.menu.view_far >= 0 && G.menu.view_far < MENU_FAR_STEPS ? G.menu.view_far : 0;
  float split_scale = 1.0f;
#ifdef __SWITCH__
  /* In 3P/4P split-screen on Switch each viewport is a quarter-screen panel; tightening far range keeps GPU pacing steady. */
  if (local_views() >= 4) split_scale = 0.68f;
  else if (local_views() == 3) split_scale = 0.75f;
#endif
  for (int i = 0; i < 3; ++i) G.rp.range[i] = G.range_base[i] * MENU_FAR_K[s] * split_scale;
  G.view_far = 20000.0f * MENU_FAR_K[s] * (split_scale < 1.0f ? 0.75f : 1.0f);
  snd_split_clear();
  for (int p = 0; p < G.local_n; ++p) {
    const menu_state *m = &G.local_menu[p];
    snd_set_car_p(p, specs[p].type, specs[p].power), snd_set_own(p, cardlc_sound(CARDB_CARS[m->maker][m->car].colors[0].pack));
  }
  for (int p = G.local_n; p < CAR_VERSUS_MAX; ++p) snd_set_own(p, NULL); /* (a bigger race's before) */
  snd_set_rev_tone(G.menu.rev_tone_on);
  snd_car_mute(0);
  if (G.menu.song <= 0) G.menu.song = 1 + (rand() % 18);

  G.local_paused = 0;
  G.local_pause_by = 0;
  G.menu.pause.open = 0;
  G.local_pause_sel = 0;
  G.local_res_sel = 0;
  G.local_over_frames = 0;
#ifndef FURA_LITE
  G.local_result.n = 0;
#endif
  G.time_shown = (int)G.local_car[0].race.time_left;
  G.count_shown = 0;
  G.sign = 0;
  G.sign_t = 0;
  G.race_frames = 0;
  G.in_menu = 0;
  G.local_phase = 4;
  char cpus[CAR_VERSUS_MAX + 1] = "", levels[CAR_VERSUS_MAX + 1] = "";
  for (int p = 0; p < G.local_n; ++p) cpus[p] = (char)('0' + G.local_cpu[p]), levels[p] = (char)('0' + G.local_cpu_diff[p]);
  fprintf(stderr, "local mp: started %dP %s race (cpus=%s levels=%s boost=%d), ramp %d (%s), course %d, %d km, zone %d\n",
          G.local_n, G.local_full_1p ? "full-1P NPC" : "split",
          cpus, levels, G.local_ai_boost,
          G.local_ramp, menu_vs_ramp_name(G.local_ramp), G.local_course, G.local_km, G.local_zone);
#ifndef FURA_LITE
  char teams[CAR_VERSUS_MAX + 1] = "";
  for (int p = 0; p < G.local_n; ++p) teams[p] = G.local_team[p] ? (char)('A' + G.local_team[p] - 1) : '-';
  fprintf(stderr, "local mp: %d teams (%s, by %s), start places%s\n", G.local_teams, teams, G.local_first_car ? "the first car" : "points", places);
  for (int p = 0; p < G.local_n; ++p) {
    const vs_dress_t *d = &G.local_dress[p];
    if (d->aero || d->bonnet || d->wing || d->mirror || d->wheel || d->vinyl || d->neon)
      fprintf(stderr, "local mp: %dP %s aero %d bonnet %d wing %d mirror %d wheel %d sticker %d neon %d\n", p + 1, CARDB_PACKS[cardb_base_pack(G.local_pack[p])], d->aero, d->bonnet, d->wing, d->mirror, d->wheel, d->vinyl, d->neon);
  }
#endif
}

/* The race's cars and course, loaded behind the menus from the tuning on (load_step, or its thread): whether the cars are in, and all of it */
static void local_load_wants(void) {
  load_wants w;
  memset(&w, 0, sizeof w);
  for (int p = 0; p < G.local_n; ++p) {
    const cardb_color *c = local_color(p);
    int have = 0;
    for (int i = 0; i < w.n; ++i) have |= w.order[i] == c->pack;
    if (!have) w.order[w.n++] = c->pack;
    have = !c->paint;
    for (int i = 0; i < w.n_paints; ++i) have |= w.paints[i] == c->pack;
    if (!have) w.paints[w.n_paints++] = c->pack;
  }
  w.first = w.n;
  w.paints_first = 1;
  if (G.track_old.n_batch || G.track_old.n_tex) wpk_free_step(&G.track_old, TRACK_FREE_STEP);
  w.hold_track = G.track_old.n_batch || G.track_old.n_tex;
  w.course = G.local_course >= 0 && G.local_course < CAR_COURSES ? G.local_course : 0;
  load_sync(&w);
}
static int local_cars_in(void) {
  for (int p = 0; p < G.local_n; ++p)
    if (!car_pack(local_color(p)->pack) || !paint_ready(local_color(p)->pack, local_color(p)->paint)) return 0;
  return 1;
}

/* what the cars wear in this race: NPC Versus' player his garage car's, the others parts by chance (CAR PARTS: RANDOM). RESTART keeps them. */
static void local_dress_up(void) {
  memset(G.local_dress, 0, sizeof G.local_dress);
  G.local_parts_at = 0;
#ifndef FURA_LITE
  unsigned rng = bench_on() ? BENCH_SEED : (unsigned)time(NULL) ^ 0x51ED270Bu ^ (unsigned)rand();
  for (int p = 0; p < G.local_n && !G.local_stock; ++p) G.local_dress[p] = menu_random_dress(G.local_menu[p].maker, G.local_menu[p].car, &rng);
#endif
  if (!G.local_npc_mode) return;
  const int mk = G.menu.maker, sl = menu_slot(&G.menu);
  G.local_dress[0] = (vs_dress_t){ G.menu.aero[mk][sl], G.menu.mirror[mk][sl], G.menu.wing[mk][sl], G.menu.bonnet[mk][sl], G.menu.wheel[mk][sl], G.menu.neon[mk][sl], G.menu.vinyl[mk][sl], G.menu.cage[mk][sl] };
  if (pack_no_bodyparts(local_color(0)->pack)) G.local_dress[0].aero = G.local_dress[0].mirror = G.local_dress[0].wing = G.local_dress[0].bonnet = G.local_dress[0].vinyl = 0;
}

/* the parts of the cars go into GL, one a call, each once its car is in (now: all of them at once); 1: nothing is left to load */
static int local_parts_step(int now) {
  if (!G.local_parts_at) { /* (room first: the menus' kits) */
    int pack[CAR_VERSUS_MAX], set[CAR_VERSUS_MAX], n = 0;
    for (int p = 0; p < G.local_n; ++p)
      if (G.local_dress[p].aero) pack[n] = local_color(p)->pack, set[n++] = G.local_dress[p].aero;
    menu_aero_only(pack, set, n);
  }
  while (G.local_parts_at < 3 * G.local_n) {
    const int p = G.local_parts_at / 3, part = G.local_parts_at % 3, pack = local_color(p)->pack;
    const vs_dress_t *d = &G.local_dress[p];
    if (!now && !car_pack(pack)) return 0;
    G.local_parts_at++;
    if (!(part == 0 ? d->aero : part == 1 ? d->wheel : d->vinyl)) continue;
    const char *page1;
    if (part == 0) menu_aero_want(pack, d->aero);
    else if (part == 1) wheel_model(d->wheel);
    else {
      wpk_scene *kit = d->aero ? menu_aero(pack, d->aero) : NULL;
      vinyl_tex(pack, kit ? d->aero : 0, local_color(p)->paint, d->vinyl, d->bonnet, &page1, kit);
    }
    if (!now) return 0;
  }
  return 1;
}

/* the tuning is done: the arcade's loading page and its cars coming in, on the whole screen, in place of a picture that stands still */
static void local_load_open(void) {
  if (track_use(car_course_city(G.local_course), G.local_zone) != 0) G.track_in = 0; /* (in already, but for the benchmark's races; without it local_race_start takes Tokyo) */
  menu_state *m = &G.local_load;
  if (G.menu.song <= 0) G.menu.song = 1 + (rand() % 18); /* (the page names it) */
  *m = G.menu;
  m->local_mp = 1;
  m->game = MENU_GAME_VS;
  m->course = G.local_course;
  m->zone = G.local_zone;
  m->vs.song_set = m->vs.practice = m->vs.tuning = 0;
  m->vs.match_n = 0;
  m->finish = m->flash = 0;
  menu_vs_loading(m);
  menu_vs_match_back(m); /* (to the page) */
  local_dress_up();
  G.local_load_in = G.local_load_skip = G.local_load_t = 0;
  G.local_phase = 6;
}

/* the cars coming in: vslist.h (Lite: the arcade's screen) */
static void local_load_cars(void) {
  menu_state *m = &G.local_load;
  m->vs.match_n = G.local_n;
  m->vs.match_me = -1;
#ifndef FURA_LITE
  m->vs.match_lanes = 1;
#endif
  m->vs.match_teams = G.local_teams;
  local_km_set();
  m->vs.ramp = G.local_ramp, m->vs.km = G.local_km;
  for (int p = 0; p < G.local_n; ++p) {
    const int own = G.local_npc_mode && !p;
    const menu_state *s = &G.local_menu[p];
    typeof(m->vs.match[0]) *o = &m->vs.match[p];
    memset(o, 0, sizeof *o);
    o->cpu = G.local_cpu[p];
    o->maker = s->maker, o->car = s->car, o->color = s->color;
    if (G.local_cpu[p]) o->power = G.local_power[p], o->handling = G.local_handling[p];
    else menu_tune(s, &o->power, &o->handling);
    const vs_dress_t *d = &G.local_dress[p]; /* (dressed as in the race) */
    o->aero = d->aero, o->mirror = d->mirror, o->wing = d->wing, o->bonnet = d->bonnet, o->wheel = d->wheel, o->neon = d->neon, o->vinyl = d->vinyl, o->cage = d->cage;
    o->team = G.local_team[p];
    if (own) {
      m->vs.match_me = p;
      memcpy(o->glyph, G.menu.name, sizeof o->glyph);
    } else {
      char tag[16];
      snprintf(tag, sizeof tag, G.local_cpu[p] ? "CPU%d" : "%dP", p + 1);
      menu_name_glyphs(o->glyph, tag);
    }
  }
  menu_vs_match(m);
}

static void local_load_frame(float dt, double frame_start) {
  static double at, worst, since; /* (the longest picture and the whole time, for the log) */
  menu_state *m = &G.local_load;
  if (!G.local_load_t) worst = 0, since = frame_start;
  else if (frame_start - at > worst) worst = frame_start - at;
  at = frame_start;
  G.in_menu = 1;
  local_load_wants();
  const int dressed = local_parts_step(0);
  const int late = ++G.local_load_t > PRE_WAIT_MAX; /* (something does not come: local_race_start loads it, or goes without) */
  m->vs.match_wait = G.seen.track != 2 && !late;
  menu_update(m, menu_dt(dt));
  if (G.local_load_skip && m->screen == MENU_VS_MATCH) menu_vs_match_skip(m);
  m->vs.match_sub = local_load_smooth() && !menu_vs_match_waits(m) ? fminf(m->acc * 60.0f, 1.0f) : 0.0f;
  G.local_load_skip = 0;
  if (m->screen == MENU_VS_MATCH ? menu_vs_match_done(m) : !G.local_load_in && m->t >= VS_LOADING_MIN && ((local_cars_in() && dressed) || late)) {
    if (!G.local_load_in) local_load_cars(), G.local_load_in = 1;
    else menu_vs_match_back(m);
  }
  if (m->screen != MENU_VS_MATCH && G.local_load_in && (G.seen.track == 2 || late)) {
    fprintf(stderr, "local mp: loaded, %d frames, %.1f s after the tuning (the longest %.0f ms)\n", G.local_load_t, (frame_start - since) * 1e-3, worst);
    local_race_start();
    fprintf(stderr, "local mp: race set up in %.0f ms\n", now_ms() - frame_start);
    return;
  }
  menu_scene scene;
  const int has3d = menu_scene3d(m, &scene);
  scene_mask_bodyparts(has3d ? &scene : NULL); /* (the kits stay in for the race: local_parts_step) */
  wheel_sync(has3d ? &scene : NULL);
  livery_sync(has3d ? &scene : NULL);
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, G.fb_w, G.fb_h);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  menu_draw(m, G.hud.screen_w, G.hud.screen_h, has3d ? menu_draw3d : NULL, &scene, mini_draw);
  if (G.edge > 0 && !menu_photo_bg() && !anm_wide_drawn()) wide_sides();
  const int moves = menu_vs_match_moves(m);
  G.load_hurry = m->screen != MENU_VS_MATCH || menu_vs_match_waits(m) || (!G.loader && m->vs.match_lanes && !moves);
  G.load_wait = 0;
  if (!G.loader && !moves) load_step(frame_start); /* (a step in the frame itself would show in the cars' way; once they stand it takes all the time it wants) */
}

/* Local Match & NPC Versus reuse the authentic arcade menu_pause_draw / menu_pause_update dialog! */

/* the seat's badge, its right end at x1: 1P, 3P CPU, and in NPC Versus RIVAL 2 */
static void local_seat_badge(int seat, float x1, float y, float px) {
  const float *c = LOCAL_PCOL[seat & 3];
  char tag[24];
  int cpus = 0, nth = 0;
  for (int p = 0; p < G.local_n; ++p) cpus += G.local_cpu[p], nth += G.local_cpu[p] && p <= seat;
  if (G.local_phase == 1 && G.local_cpu[seat] && G.local_n > 4) snprintf(tag, sizeof tag, "CPU %d / %d", nth, cpus);
  else if (G.local_npc_mode && seat) snprintf(tag, sizeof tag, G.local_teams && G.local_team[seat] == G.local_team[0] ? "TEAMMATE %d" : "RIVAL %d", seat);
  else if (G.local_teams) snprintf(tag, sizeof tag, G.local_cpu[seat] ? "%dP CPU   TEAM %c" : "%dP   TEAM %c", seat + 1, 'A' + G.local_team[seat] - 1);
  else snprintf(tag, sizeof tag, G.local_cpu[seat] ? "%dP CPU" : "%dP", seat + 1);
  const float w = hud_ui_text_width(tag, px) + 8.0f * px;
  hud_ui_rrect(x1 - w, y, w, 11.5f * px, 2.0f * px, c[0], c[1], c[2], 0.95f);
  hud_ui_text(tag, x1 - w + 4.0f * px, y + 2.1f * px, px, 1, 1, 1, 1);
}

static void local_draw_seat_frame(int seat, int vw, int vh) {
  const float *c = LOCAL_PCOL[seat & 3];
  hud_ui_begin_px((float)vw, (float)vh);
  /* Thin colored frame border */
  const int mine = G.local_cpu[seat] && local_pick_seat() == seat; /* (1P chooses for this CPU now: a thicker frame) */
  float t = mine ? 7.0f : 3.0f;
  if (G.local_phase == 1 && G.local_cpu[seat] && !mine && !G.local_menu[seat].local_done) hud_ui_rect(0, 0, (float)vw, (float)vh, 0, 0, 0, 0.55f); /* (not its turn yet) */
  hud_ui_rect(0, 0, (float)vw, t, c[0], c[1], c[2], 0.9f);
  hud_ui_rect(0, (float)vh - t, (float)vw, t, c[0], c[1], c[2], 0.9f);
  hud_ui_rect(0, 0, t, (float)vh, c[0], c[1], c[2], 0.9f);
  hud_ui_rect((float)vw - t, 0, t, (float)vh, c[0], c[1], c[2], 0.9f);
  /* Player badge top-right of each menu viewport (keeps top-left header text clear) */
  local_seat_badge(seat, (float)vw - 8.0f, 8.0f, 1.9f);
  hud_ui_end();
}

/* a seat's cars on show loaded, at once; the maker select's only when the cursor has stood on a button for a third of a second */
static load_wants local_shown; /* the cars on show in all the views, this frame (car_dlc_trim) */
static void local_scene_load(menu_state *m, const menu_scene *s) {
  for (int i = 0; i < s->n && local_shown.n < NPACKS; ++i) local_shown.order[local_shown.n++] = s->cars[i].pack;
  m->maker_ready = scene_ready(s);
  if (m->maker_ready || (m->screen == MENU_MAKER && (m->from >= 0 || m->t < 20))) return;
  for (int i = 0; i < s->n; ++i) pack_load_now(s->cars[i].pack, s->cars[i].paint != 0);
  load_sync(NULL);
}
static void local_menu_frame(float dt, double frame_start) {
  (void)frame_start;
  G.in_menu = 1;
  double now = now_ms() * 1e-3;

  /* Phase 2: sync live map vote cursors and tally winner */
  if (G.local_phase == 2) {
    for (int p = 0; p < G.local_n; ++p) {
      for (int q = 0; q < G.local_n && q < MENU_VS_PLAYERS; ++q) {
        G.local_menu[p].vs.other[q] = G.local_menu[q].vs.voted ? G.local_menu[q].vs.vote : G.local_menu[q].vs.item;
        G.local_menu[p].vs.other_vote[q] = G.local_menu[q].vs.voted;
      }
    }
  }

  /* Step every seat independently */
  const int picked = local_pick_seat();
  for (int p = 0; p < G.local_n; ++p) menu_update(&G.local_menu[p], dt);
  if (G.local_phase == 1) { /* (1P goes on to the next CPU: after a RANDOM it starts on RANDOM again) */
    const int next = local_pick_seat();
    if (next > picked && G.local_menu[picked].local_random && G.local_cpu[next]) menu_local_random(&G.local_menu[next]);
  }

  if (G.local_phase == 1) {
    for (int p = 0; p < G.local_n; ++p) {
      if (!G.local_menu[p].local_back_lobby) continue;
      local_seat_back(p);
      if (G.local_phase == 0) return;
    }
    int all_done = 1;
    for (int p = 0; p < G.local_n; ++p) all_done &= G.local_menu[p].local_done != 0;
    if (all_done) {
      local_random_cars();
      local_enter_map();
    }
  } else if (G.local_phase == 2) {
    int again = 0;
    for (int p = 0; p < G.local_n; ++p) again |= G.local_menu[p].local_back_lobby && !p, G.local_menu[p].local_back_lobby = 0; /* (another player's does nothing) */
    if (again) {
      local_cars_again();
      if (G.local_phase == 0) return;
    } else if (G.local_menu[0].vs.area_final < 0) {
      int votes[MENU_VS_CARDS] = { 0 }, all = 1;
      int expired = G.local_menu[0].vs.timer == 0;
      for (int p = 0; p < G.local_n; ++p) {
        int v = G.local_menu[p].vs.voted;
        int card = v ? G.local_menu[p].vs.vote : G.local_menu[p].vs.item;
        if (v == 2) continue; /* omakase */
        if (!v) {
          all = 0;
          if (!expired || card <= 0 || card >= MENU_VS_CARDS) continue;
        }
        if (card > 0 && card < MENU_VS_CARDS) votes[card]++;
      }
      if (all || expired) {
        int best = 0, n_best = 0, tie[MENU_VS_CARDS];
        for (int k = 1; k < MENU_VS_CARDS; ++k)
          if (votes[k] > best) best = votes[k];
        for (int k = 1; k < MENU_VS_CARDS; ++k)
          if (votes[k] == best && best) tie[n_best++] = k;
        int win = n_best ? tie[rand() % n_best] : menu_vs_random_card();
        local_area_set(win, now);
      }
    } else if (now - G.local_final_at >= VS_REVEAL && !G.local_menu[0].roll.on) {
      const signed char *ar = AREA_RAMP[0];
      for (int a = 0; a < 8; ++a)
        if (G.local_ramp >= AREA_RAMP[a][0] && G.local_ramp < AREA_RAMP[a][0] + AREA_RAMP[a][1]) ar = AREA_RAMP[a];
      for (int p = 0; p < G.local_n; ++p) menu_local_roll(&G.local_menu[p], ar[0], ar[1], G.local_ramp);
    } else if (menu_local_roll_done(&G.local_menu[0])) {
      G.local_course = VS_RAMP_COURSE[G.local_ramp];
      int tmode = G.local_npc_mode ? G.menu.npc_time : G.menu.local_time;
      G.local_zone = tmode == 2 ? (rand() & 1) : tmode;
      if (track_use(car_course_city(G.local_course), G.local_zone) != 0) {
        G.local_zone = 0;
        if (track_use(car_course_city(G.local_course), 0) != 0) track_open(CAR_TOKYO, 0);
      }
      local_enter_tune();
    }
  } else if (G.local_phase == 3) {
    if (G.local_cpu_tune_t > 0) {
      if (--G.local_cpu_tune_t == 0) {
        local_load_open();
        return;
      }
    } else {
      int all_tuned = 1;
      for (int p = 0; p < G.local_n; ++p) all_tuned &= G.local_menu[p].vs.tuned != 0;
      if (all_tuned || G.local_menu[0].vs.tune_timer == 0) {
        if (G.local_npc_mode) {
          int pw, hd;
          menu_tune(&G.local_menu[0], &pw, &hd);
          npc_tunes(pw + hd);
        }
        local_load_open();
        return;
      }
    }
  }

  for (int p = 0; p < G.local_n && local_shown.n < NPACKS; ++p) local_shown.order[local_shown.n++] = local_color(p)->pack;
  car_dlc_trim(&local_shown); /* (the last frame's: this one's are loaded as they are drawn) */
  local_shown.n = 0;

  /* Render either Full-Screen 1P (NPC Versus / AUTO) or Split-Viewport Menus */
  int orig_w = G.fb_w, orig_h = G.fb_h;
  float orig_edge = G.edge;
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, orig_w, orig_h);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

  const int pick = local_pick_seat();
  if (local_menu_full()) {
    menu_scene scene;
    int has3d = menu_scene3d(&G.local_menu[pick], &scene);
    if (has3d) local_scene_load(&G.local_menu[pick], &scene);
    G.local_menu[pick].loading = 0;
    menu_draw(&G.local_menu[pick], G.hud.screen_w, G.hud.screen_h, has3d ? menu_draw3d : NULL, &scene, mini_draw);
    if (G.local_phase == 1 && G.local_cpu[pick]) { /* (a CPU's car being chosen: whose) */
      hud_ui_begin(G.hud.screen_w, G.hud.screen_h);
      local_seat_badge(pick, 700.0f, 72.0f, 3.0f);
      hud_ui_end();
    }
    return;
  }

  GLint screen_fb = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &screen_fb);

  for (int p = 0; p < local_views(); ++p) {
    const int seat = local_seat_shown(p);
    int vx, vy, vw, vh, rot = 0;
    split_viewport_ex(local_views(), p, G.menu.local_tabletop, orig_w, orig_h, &vx, &vy, &vw, &vh, &rot);
    int rw = (rot == 90 || rot == -90) ? vh : vw;
    int rh = (rot == 90 || rot == -90) ? vw : vh;
    int use_fbo = rot != 0 && local_vp_begin(p, rw, rh);
    if (use_fbo) {
      glClearColor(0, 0, 0, 1);
      glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    int base_x = use_fbo ? 0 : vx, base_y = use_fbo ? 0 : vy;
    int base_w = use_fbo ? rw : vw, base_h = use_fbo ? rh : vh;
    /* For tall viewports (base_w/base_h < 4/3), letterbox the arcade 4:3 menu cleanly in the middle */
    int mv_x = base_x, mv_y = base_y, mv_w = base_w, mv_h = base_h;
    if (base_w * 3 < base_h * 4) {
      mv_h = (base_w * 3) / 4;
      mv_y = base_y + (base_h - mv_h) / 2;
    }
    float v_edge = ((float)mv_w * 768.0f / (float)mv_h - 1024.0f) * 0.5f;
    if (v_edge < 1.0f) v_edge = 0.0f;

    G.fb_w = mv_w;
    G.fb_h = mv_h;
    G.edge = v_edge;
    anm_view(v_edge);
    menu_wide(v_edge);
    hud_wide(v_edge, 1.0f);

    glViewport(mv_x, mv_y, mv_w, mv_h);
    glEnable(GL_SCISSOR_TEST);
    glScissor(mv_x, mv_y, mv_w, mv_h);

    menu_scene scene;
    int has3d = menu_scene3d(&G.local_menu[seat], &scene);
    if (has3d) local_scene_load(&G.local_menu[seat], &scene);
    G.local_menu[seat].loading = 0;
    menu_draw(&G.local_menu[seat], 1024.0f, 768.0f, has3d ? menu_draw3d : NULL, &scene, mini_draw);

    glViewport(base_x, base_y, base_w, base_h);
    glScissor(base_x, base_y, base_w, base_h);
    local_draw_seat_frame(seat, base_w, base_h);

    if (use_fbo) local_vp_blit(p, screen_fb, vx, vy, vw, vh, rot);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)screen_fb);

  /* Restore full framebuffer state */
  glDisable(GL_SCISSOR_TEST);
  G.fb_w = orig_w;
  G.fb_h = orig_h;
  G.edge = orig_edge;
  anm_view(orig_edge);
  menu_wide(orig_edge);
  hud_wide(orig_edge, orig_edge > 0 ? 1.2f : 1.0f);
  glViewport(0, 0, orig_w, orig_h);
}

/* seat q's car in one pass, dressed (rp has its wheels' places and its brakes) */
static void local_draw_car(int q, const mat4 *vp, const mat4 *m, const float *eye, int pass, render_params *rp) {
  const vs_dress_t *d = &G.local_dress[q];
  const int pack = G.local_pack[q], paint = G.local_paint[q];
  wpk_scene *model = car_pack(pack), *kit = d->aero ? menu_aero(pack, d->aero) : NULL;
  if (!model) return;
  wpk_paint(model, paint);
  if (kit) wpk_paint(kit, paint), wpk_share_sync(kit), model = kit; /* (two cars of a kind share the kit: painted at each draw) */
  const int body = kit ? d->aero : 0;
  rp->mirror = d->mirror, rp->wing = d->wing, rp->bonnet = d->bonnet, rp->cage = d->cage;
  rp->wheel_custom = wheel_on(d->wheel);
  tuned_parts(pack, G.local_power[q], G.local_handling[q], rp);
  const char *page1 = "";
  uint32_t vold = 0, lold = 0;
  const uint32_t vt = vinyl_tex(pack, body, paint, d->vinyl, d->bonnet, &page1, kit);
  const int vi = vinyl_on(model, vt, page1, &vold);
  const int li = G.local_npc_mode && !q ? livery_on(model, pack, body, paint, d->vinyl, G.menu.livery[G.menu.maker][menu_slot(&G.menu)], 0, 0, &lold) : -1;
  rp->pose = run_pose(q);
  wpk_draw(model, vp, m, eye, pass, rp);
  rp->pose = 0;
  vinyl_off(model, li, lold);
  vinyl_off(model, vi, vold);
  if (d->wheel) draw_wheels(d->wheel, pack, body, vp, m, eye, pass, rp);
  rp->mirror = rp->wing = rp->bonnet = rp->cage = rp->wheel_custom = 0;
  rp->body_y = rp->muffler = rp->rollbar = rp->emblem = rp->glass = rp->cleartail = 0;
}

/* its neon on the road */
static void local_draw_neon(int q, const mat4 *proj, const mat4 *view, const float *body, const float tyre[4][16], float scale) {
  const vs_dress_t *d = &G.local_dress[q];
  if (!d->neon) return;
  mat4 f;
  memcpy(f.m, body, sizeof f.m);
  const float hub = 0.25f * (tyre[0][13] + tyre[1][13] + tyre[2][13] + tyre[3][13]);
  for (int j = 0; j < 3; ++j) f.m[12 + j] += hub * f.m[4 + j];
  if (scale != 1.0f) lab_scale_mat(&f, scale);
  lights_draw_neon(proj, view, f.m, G.local_pack[q], d->aero, d->neon, &G.rp);
}

static void local_draw_race_cars(int p, const car_state *c, const mat4 *vp, const float *eye_pos, int pass, render_params *rp) {
  const car_lab_cfg *lab = car_lab_get();
  float own_s = lab->active ? lab->car_scale : 1.0f;
  float oth_s = lab->active ? lab->traffic_scale : 1.0f;
  rp->over = 0;
  rp->over_glass = 0;
  /* Other players' cars (rivals 0..local_n-2 in PCB order skipping p) */
  for (int i = 0; i < G.local_n - 1; ++i) {
    if (!c->rival_shown[i]) continue;
    int q = i < p ? i : i + 1;
    mat4 m;
    memcpy(m.m, c->rival_body[i], sizeof m.m);
    float eye[3];
    eye_in(&m, eye_pos, eye);
    float rs = G.local_cpu[q] ? oth_s : own_s;
    if (rs != 1.0f) lab_scale_mat(&m, rs);
    rp->wheels = (const float (*)[16])c->rival_tyre[i];
    rp->wheel_rot = c->rival_tyre_rot[i];
    rp->braking = c->rival_brake[i];
    local_draw_car(q, vp, &m, eye, pass, rp);
    rp->wheels = NULL;
  }
  /* Traffic & oncoming cars (always active in arcade versus physics) */
  for (int i = 0; i < c->n_traffic; ++i) {
    const car_traffic *t = &c->traffic[i];
    mat4 m;
    memcpy(m.m, t->body, sizeof m.m);
    float eye[3];
    eye_in(&m, eye_pos, eye);
    if (oth_s != 1.0f) lab_scale_mat(&m, oth_s);
    if (G.traffic[t->model].n_batch) wpk_draw(&G.traffic[t->model], vp, &m, eye, pass, rp);
  }
  for (int i = 0; i < c->n_oncomer; ++i) {
    const car_traffic *t = &c->oncomer[i];
    mat4 m;
    memcpy(m.m, t->body, sizeof m.m);
    float eye[3];
    eye_in(&m, eye_pos, eye);
    if (oth_s != 1.0f) lab_scale_mat(&m, oth_s);
    if (G.traffic[t->model].n_batch) wpk_draw(&G.traffic[t->model], vp, &m, eye, pass, rp);
  }
  /* Own car (all views except bumper/roof cam) */
  if (!local_view_roof(p)) {
    {
      float range = rp->range[WPK_GROUND];
      rp->range[WPK_GROUND] = 1e9f;
      mat4 car_m;
      memcpy(car_m.m, c->body, sizeof car_m.m);
      float eye_car[3];
      eye_in(&car_m, eye_pos, eye_car);
      if (own_s != 1.0f) lab_scale_mat(&car_m, own_s);
      rp->wheels = (const float (*)[16])c->tyre;
      rp->wheel_rot = c->tyre_rot;
      rp->braking = c->brake;
      local_draw_car(p, vp, &car_m, eye_car, pass, rp);
      rp->wheels = NULL;
      rp->range[WPK_GROUND] = range;
    }
  }
}

static void local_draw_shadows(int p, const car_state *c, const mat4 *vp) {
  const wpk_scene *s[1 + CAR_OTHERS + CAR_TRAFFIC];
  mat4 mvp[1 + CAR_OTHERS + CAR_TRAFFIC];
  int n = 0;
  const car_lab_cfg *lab = car_lab_get();
  float own_s = lab->active ? lab->car_scale : 1.0f;
  float oth_s = lab->active ? lab->traffic_scale : 1.0f;
  if (!local_view_roof(p)) {
    wpk_scene *m = car_pack(G.local_pack[p]);
    if (m) s[n] = m, shadow_of_scaled(vp, c->body, G.local_cpu[p] ? oth_s : own_s, &mvp[n++]);
  }
  for (int i = 0; i < G.local_n - 1; ++i) {
    if (!c->rival_shown[i]) continue;
    int q = i < p ? i : i + 1;
    wpk_scene *m = car_pack(G.local_pack[q]);
    if (m) s[n] = m, shadow_of_scaled(vp, c->rival_body[i], G.local_cpu[q] ? oth_s : own_s, &mvp[n++]);
  }
  for (int i = 0; i < c->n_traffic && n < 1 + CAR_OTHERS + CAR_TRAFFIC; ++i) {
    const car_traffic *t = &c->traffic[i];
    if (!G.traffic[t->model].n_batch) continue;
    s[n] = &G.traffic[t->model];
    shadow_of_scaled(vp, t->body, oth_s, &mvp[n++]);
  }
  render_shadows(s, mvp, n, &G.rp);
}

static int local_place(int p) {
  const car_race *r = &G.local_car[p].race;
  const int place = r->vs_place > 0 ? r->vs_place : r->vs_rank + 1;
  return place < 1 ? 1 : place > G.local_n ? G.local_n : place;
}

#ifndef FURA_LITE
#define LOCAL_FINISH 270 /* frames from the end of the race to its result page (each car's place comes in) */
static int local_result_on(void) { return G.local_n > 1 && (G.local_phase == 4 || G.local_phase == 5) && G.local_over_frames >= LOCAL_FINISH; } /* (it stays under Continue?) */
static int local_result_page(void) { return local_result_on() && G.local_phase == 4; } /* alone on the screen: any key goes on */

/* each car's place, and how the teams stand. While they race by what each car has to go: the copies' own ranks may give a place twice for a frame */
static void local_team_rank(int place[CAR_VERSUS_MAX], int order[BIG_TEAMS], int score[BIG_TEAMS + 1]) {
  int over = 1;
  for (int p = 0; p < G.local_n; ++p) over &= G.local_car[p].race.vs_place > 0;
  for (int p = 0; p < G.local_n; ++p) {
    place[p] = over ? local_place(p) : 1;
    for (int q = 0; !over && q < G.local_n; ++q) {
      const float d = G.local_car[q].race.remain - G.local_car[p].race.remain;
      place[p] += d < 0.0f || (d == 0.0f && q < p);
    }
  }
  big_team_rank(G.local_n, G.local_teams, G.local_team, place, G.local_first_car, order, score);
}

/* the result page's cars and numbers, by place */
static void local_result_open(void) {
  menu_standing *r = &G.local_result;
  menu_state *m = &G.local_load;
  int place[CAR_VERSUS_MAX], seat[CAR_VERSUS_MAX];
  memset(r, 0, sizeof *r);
  r->n = G.local_n, r->teams = G.local_teams, r->first_car = G.local_first_car;
  local_team_rank(place, r->order, r->score);
  for (int p = 0; p < G.local_n; ++p) {
    int k = p;
    for (; k > 0 && place[seat[k - 1]] > place[p]; --k) seat[k] = seat[k - 1];
    seat[k] = p;
  }
  r->time = G.local_car[seat[0]].race.total;
  *m = G.menu;
  m->local_mp = 1, m->game = MENU_GAME_VS;
  local_load_cars();
  typeof(m->vs.match[0]) by_seat[MENU_MATCH_CARS];
  memcpy(by_seat, m->vs.match, sizeof by_seat);
  const int me = m->vs.match_me;
  for (int k = 0; k < G.local_n; ++k) {
    m->vs.match[k] = by_seat[seat[k]], r->seat[k] = seat[k];
    if (seat[k] == me) m->vs.match_me = k;
    r->gap[k] = k ? fmaxf(G.local_left[seat[k]] - G.local_left[seat[0]], r->gap[k - 1]) : 0.0f;
    fprintf(stderr, "local mp: result %d: seat %d, %.0f m\n", k + 1, seat[k] + 1, (double)r->gap[k]);
  }
  for (int i = 0; i < r->teams; ++i) fprintf(stderr, "local mp: team %c, place %d: %d\n", 'A' + r->order[i] - 1, i + 1, r->score[r->order[i]]);
}

/* the page after the race (vsresult.h) */
static void local_draw_result(void) {
  if (!G.local_result.n) local_result_open();
  G.local_result.t = G.local_over_frames - LOCAL_FINISH + (G.local_phase == 5 ? G.menu.pause.open : 0); /* (its lights go on under Continue?) */
  menu_scene scene;
  const int has3d = menu_standing_scene3d(&G.local_load, &G.local_result, &scene);
  scene_mask_bodyparts(has3d ? &scene : NULL);
  wheel_sync(has3d ? &scene : NULL);
  livery_sync(has3d ? &scene : NULL);
  glDepthMask(GL_TRUE);
  glClear(GL_DEPTH_BUFFER_BIT);
  menu_standing_draw(&G.local_load, &G.local_result, G.hud.screen_w, G.hud.screen_h, has3d ? menu_draw3d : NULL, &scene);
}
#endif

/* the others with a box in view p's race HUD, for a second at least: in a race of more than 4 the leader, the one ahead and the one behind (big_boxes);
 * in a team battle opponents only, and last (mates) the nearest teammate */
static int local_boxes(int p, const car_state *c, int pick[HUD_VS_BOXES], int *mates) {
  *mates = 0;
#ifndef FURA_LITE
  if (G.local_n > 4 || G.local_teams) {
    static struct { int n, at, mates, pick[HUD_VS_BOXES]; } keep[CAR_VERSUS_MAX];
    typeof(keep[0]) *k = &keep[p];
    if (G.race_frames < k->at || G.race_frames >= k->at + 60 || !k->n) {
      unsigned char mate[CAR_OTHERS];
      int now[HUD_VS_BOXES], m = 0;
      for (int i = 0; i < G.local_n - 1; ++i) mate[i] = G.local_teams && G.local_team[i < p ? i : i + 1] == G.local_team[p];
      const int n = big_team_boxes(c->race.vs_gap, c->race.vs_on, mate, G.local_n - 1, now, &m);
      if (n) k->n = n, k->at = G.race_frames, k->mates = m, memcpy(k->pick, now, sizeof now);
    }
    *mates = k->mates;
    memcpy(pick, k->pick, sizeof k->pick);
    return k->n;
  }
#endif
  (void)p, (void)c, (void)pick;
  return G.local_n - 1;
}

static const char *team_note(int p) { /* (ai_bench's end in a team battle) */
  static char t[48];
  *t = 0;
#ifndef FURA_LITE
  if (G.local_teams) snprintf(t, sizeof t, " team=%c mates=%d lets=%d", 'A' + G.local_team[p] - 1, G.local_ai[p].mate_touches, G.local_ai[p].lets);
#endif
  return t;
}

static int share_px(int px, float share) { int v = (int)((float)px * share + 0.5f); return v < 8 ? 8 : v; }
/* seat p's 3D into the viewport (rv_w x rv_h of the screen, or fewer pixels of that shape); its camera for the HUD's marks */
static void local_draw_view(int p, int rv_w, int rv_h, mat4 *view_out, mat4 *proj_out) {
  glClearColor(G.rp.fog_color[0], G.rp.fog_color[1], G.rp.fog_color[2], 1);
  glDepthMask(GL_TRUE);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  if (freecam_active() && p == freecam_car()) freecam_picture(&G.local_car[p], 1.0f);
  const car_state *c = &G.local_car[p];
  float aspect = (float)rv_w / (float)rv_h;
  float ref_aspect = aspect < (4.0f / 3.0f) ? aspect : (4.0f / 3.0f);
  float fovy = 2.0f * atanf(tanf(c->cam_fov * 0.5f) / ref_aspect);
  if (local_view_roof(p) && G.menu.roof_fov > 0 && G.menu.roof_fov < MENU_ROOF_FOVS)
    fovy = MENU_ROOF_FOV[G.menu.roof_fov] * ((float)M_PI / 180.0f);
  const mat4 proj = mat4_perspective(fovy, aspect, c->cam_near, G.view_far);
  mat4 view;
  memcpy(view.m, c->cam_view, sizeof view.m);
  *view_out = view, *proj_out = proj;
  mat4 vp = mat4_mul(proj, view);
  mat4 ident = mat4_identity();

  /* Per-player junction arrow visibility */
  for (int i = 0; i < G.n_arrows; ++i) G.arrow_visible[i] = !G.arrow_switched[i];
  for (int k = 0; k < 2; ++k) {
    const char *name = car_jct_block_name(c->jct_block[k]);
    for (int i = 0; name && i < G.n_arrows; ++i)
      if (same_name(G.arrow_names[i], name)) G.arrow_visible[i] = 1;
  }
  if (G.track_city == CAR_HAKONE) {
    int pl = c->race.place;
    int hk = (pl == 0x3a || (pl == 0x3d && c->race.place_at * 0.001f >= 100.0f)) ? 1
           : (pl == 0x3c || (pl == 0x3b && c->race.place_at * 0.001f >= 100.0f)) ? 2 : 0;
    for (int i = 0; i < G.n_arrows; ++i) {
      if (same_name(G.arrow_names[i], "hk_for")) G.arrow_visible[i] = hk == 1;
      if (same_name(G.arrow_names[i], "hk_back")) G.arrow_visible[i] = hk == 2;
    }
  }
  G.rp.object_visible = G.arrow_visible;
  G.rp.n_objects = G.n_arrows;

  /* Skybox */
  wpk_scene *sky = &G.sky[G.track_zone];
  if (sky->n_batch) {
    mat4 sky_vp = mat4_mul(mat4_perspective(fovy, aspect, 100.0f, 600000.0f), view);
    mat4 sky_m = mat4_identity();
    sky_m.m[12] = c->cam_pos[0];
    sky_m.m[13] = c->cam_pos[1] - SKY_DROP;
    sky_m.m[14] = c->cam_pos[2];
    const float sky_eye[3] = { 0, SKY_DROP, 0 };
    render_params sky_rp = { .fog_far = 2e9f, .fog_near = 1e9f, .range = { 1e9f, 1e9f, 1e9f } };
    memcpy(sky_rp.grade, G.rp.grade, sizeof sky_rp.grade);
    render_begin(&sky_rp);
    for (int pass = 0; pass < WPK_PASSES; ++pass) {
      render_blend_pass(pass == WPK_BLEND);
      wpk_draw(sky, &sky_vp, &sky_m, sky_eye, pass, &sky_rp);
    }
    render_blend_pass(0);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
  }

  /* World + arrows + all cars + shadows */
  set_car_light(&G.rp, &CAR_LIGHT[G.track_city][G.track_zone], &view);
  render_begin(&G.rp);
  for (int pass = 0; pass < WPK_PASSES; ++pass) {
    render_blend_pass(pass == WPK_BLEND);
    wpk_draw(&G.track, &vp, &ident, c->cam_pos, pass, &G.rp);
    wpk_draw(&G.arrows[G.track_zone], &vp, &ident, c->cam_pos, pass, &G.rp);
    local_draw_race_cars(p, c, &vp, c->cam_pos, pass, &G.rp);
    if (pass == WPK_CUTOUT) local_draw_shadows(p, c, &vp);
  }

  /* Headlight pools, street lights, goal lights (scaled to match Lab car sizes) */
  const car_lab_cfg *lab = car_lab_get();
  float own_s = lab->active ? lab->car_scale : 1.0f;
  float oth_s = lab->active ? lab->traffic_scale : 1.0f;
  float spot_buf[1 + CAR_OTHERS][16];
  const float *spot[1 + CAR_OTHERS];
  int ns = 0;
  if (c->spot && !run_is(car_pack(G.local_pack[p]))) {
    float ps = G.local_cpu[p] ? oth_s : own_s;
    lab_scale_body(c->body, ps, spot_buf[ns]);
    spot[ns] = spot_buf[ns];
    ns++;
  }
  for (int i = 0; i < G.local_n - 1; ++i)
    if (c->rival_shown[i] && c->rival_spot[i] && !run_is(car_pack(G.local_pack[i < p ? i : i + 1]))) {
      int q = i < p ? i : i + 1;
      float rs = G.local_cpu[q] ? oth_s : own_s;
      lab_scale_body(c->rival_body[i], rs, spot_buf[ns]);
      spot[ns] = spot_buf[ns];
      ns++;
    }
  lights_draw_spots(&proj, &view, spot, ns, G.track_zone == 1, &G.rp);
  if (!local_view_roof(p)) local_draw_neon(p, &proj, &view, c->body, c->tyre, own_s);
  for (int i = 0; i < G.local_n - 1; ++i)
    if (c->rival_shown[i]) local_draw_neon(i < p ? i : i + 1, &proj, &view, c->rival_body[i], c->rival_tyre[i], G.local_cpu[i < p ? i : i + 1] ? oth_s : own_s);
  lights_draw(&proj, &view, G.track_zone == 1, G.rp.time, &G.rp);
  lights_draw_goal(&proj, &view, &c->race, G.rp.time, &G.rp);
  junction_draw_slot(p, &proj, &view, &G.rp);
  render_blend_pass(0);
}

static void local_race_frame(float dt) {
  /* Update authentic arcade Pause or Post-Race Continue? dialog when open */
  if (G.local_paused || G.local_phase == 5) {
    if (G.local_paused && G.local_phase == 4 && !G.menu.pause.post_race) { G.menu.pause.free_cam = freecam_local_ok(); G.menu.pause.replay = replay_available(); }
    int pr = menu_pause_update(&G.menu, dt);
    if (pr == MENU_REPLAY) {
      G.local_paused = 0;
      G.local_pause_by = 0;
      G.menu.pause.open = 0;
      replay_enter();
    } else if (pr == MENU_FREECAM) {
      G.local_paused = 0;
      G.local_pause_by = 0;
      G.menu.pause.open = 0;
      freecam_local_enter();
    } else if (pr == MENU_RESUME) {
      G.local_paused = 0;
      G.local_pause_by = 0;
      G.menu.pause.open = 0;
    } else if (pr == MENU_RESTART) {
      G.local_paused = 0;
      G.local_pause_by = 0;
      G.menu.pause.open = 0;
      local_race_start();
      return;
    } else if (pr == MENU_NEW_RACE) {
      G.local_paused = 0;
      G.local_pause_by = 0;
      G.menu.pause.open = 0;
      freecam_close(&G.local_car[freecam_car()]);
      car_sim_free_extras();
      car_sim_select(0);
      car_set_ai_pilot(0);
      hud_set_slot(0);
      hud_set_local_vs(0);
      hud_set_vs(NULL, 0, 0);
      haptic_reset_all();
      snd_quiet();
      car_lab_reset();
      G.in_menu = 1;
      local_seats_open();
      return;
    } else if (pr == MENU_LEAVE) {
      G.local_paused = 0;
      G.local_pause_by = 0;
      G.menu.pause.open = 0;
      local_mp_exit();
      return;
    }
  }

  { /* test: MT3DX_FREECAM=<frame>[:mode[:moving[:hidden]]] opens the NPC Versus Free Cam at a race's frame */
    static int ff = -2, fmode, fmoving, fhidden;
    if (ff == -2) {
      const char *e = getenv("MT3DX_FREECAM");
      ff = e ? atoi(e) : 0;
      if (e && sscanf(e, "%*d:%d:%d:%d", &fmode, &fmoving, &fhidden) < 1) fmode = fmoving = fhidden = 0;
    }
    if (ff > 0 && !freecam_active() && !G.local_paused && freecam_local_ok() && G.race_frames == ff && G.local_car[0].race.state == CAR_RACE_RUN) {
      freecam_local_enter();
      freecam_test(fmode, fmoving, fhidden, getenv("MT3DX_FREECAM_AUTO") ? atoi(getenv("MT3DX_FREECAM_AUTO")) : 0);
    }
  }
#ifndef FURA_LITE
  {
    const char *e = getenv("MT3DX_REPLAY"); /* (as in a race of one's own: frame[:camera[:seconds]]) */
    int rf = e ? atoi(e) : 0, rcam = 3;
    float rsec = -1.0f;
    if (e && strchr(e, ':')) {
      rcam = atoi(strchr(e, ':') + 1);
      if (strchr(strchr(e, ':') + 1, ':')) rsec = (float)atof(strchr(strchr(e, ':') + 1, ':') + 1);
    }
    if (rf > 0 && !freecam_active() && !G.local_paused && freecam_local_ok() && G.race_frames == rf && G.local_car[0].race.state == CAR_RACE_RUN && replay_available()) {
      replay_enter();
      freecam_test(rcam, 0, 0, 0);
      if (rsec >= 0.0f) freecam_replay_seek(rsec);
    }
  }
#endif
  if (local_watch() && G.local_phase == 4 && !freecam_active()) freecam_local_enter();
  { /* test: MT3DX_WATCH=<car>[:<mode>[:<moving>]] what the Free Cam follows from frame 300 on (a spectator's: MT3DX_LOCAL_TEST=4:watch; NPC Versus': MT3DX_FREECAM) */
    static int asked;
    int car = 0, cam = 0, moving = 1;
    if (!asked && freecam_active() && !freecam_replay_active() && G.race_frames >= 300 && getenv("MT3DX_WATCH")) {
      asked = 1;
      sscanf(getenv("MT3DX_WATCH"), "%d:%d:%d", &car, &cam, &moving);
      for (int i = 0; i < car; ++i) freecam_next_car();
      freecam_test(cam, moving, 0, 0);
    }
  }
  if (freecam_active() && local_watch() && !freecam_input()) {
    /* (the pause menu over the spectator's picture) */
  } else if (freecam_active()) { /* the local race's Free Cam: its controls once a frame, frozen or not; it closes with the race's run (a spectator's with the race) */
    car_state *c0 = &G.local_car[0];
    if (!local_watch() && (G.local_phase != 4 || c0->race.state != CAR_RACE_RUN)) {
      capture_stop();
      if (replay_saved) *c0 = *replay_saved, free(replay_saved), replay_saved = NULL;
      freecam_close(&G.local_car[freecam_car()]);
    } else {
      if (!G.local_paused && G.local_phase == 4) {
        int place[CAR_VERSUS_MAX];
        unsigned char over[CAR_VERSUS_MAX];
        for (int p = 0; p < G.local_n; ++p) {
          place[p] = local_place(p), over[p] = G.local_car[p].race.over != 0;
        }
        freecam_focus(dt, place, over);
      }
      const int was = freecam_car(); /* (its own buttons and keys change it between the frames) */
      if (was != G.fc_car) freecam_switch(&G.local_car[G.fc_car], &G.local_car[was]), G.fc_car = was;
      const car_state *c = &G.local_car[was];
      freecam_step(dt, c, G.menu.axis_raw);
      const int place = local_place(was);
      const float kmh = car_kmh(c) * (G.menu.speed_mph ? 0.621371f : 1.0f);
      char info[96], who[24];
      snprintf(who, sizeof who, "%dP%s", was + 1, G.local_cpu[was] ? " CPU" : "");
      if (G.local_teams) snprintf(who + strlen(who), sizeof who - strlen(who), "   TEAM %c", 'A' + G.local_team[was] - 1);
      if (c->race.over) snprintf(info, sizeof info, "%s   FINISHED, PLACE %d OF %d", who, place, G.local_n);
      else snprintf(info, sizeof info, "%s   PLACE %d OF %d   %.0f %s   %.1f KM TO GO", who, place, G.local_n, (double)kmh, G.menu.speed_mph ? "MPH" : "KM/H", (double)fmaxf(c->race.remain, 0.0f) * 0.001);
      freecam_info(info);
      if (freecam_replay_active()) replay_unpack(freecam_replay_t(), c0), run_replay(c0, dt);
      if (freecam_take_exit()) {
        capture_stop();
        if (replay_saved) *c0 = *replay_saved, free(replay_saved), replay_saved = NULL;
        if (!local_watch()) freecam_close(&G.local_car[was]);
        G.local_paused = 1;
        G.local_pause_by = 1;
        menu_pause_open_local(&G.menu, 0, 1);
      }
    }
  }
  for (int p = 0; p < G.local_n; ++p) { /* (the Free Cam went on to another car, or the race's views are back: frozen or not, what is round it) */
    static unsigned was; /* (the last picture's) */
    const unsigned bit = 1u << p;
    if (local_seen(p) && !(was & bit) && G.race_frames) car_sim_select(p), car_look_round(&G.local_car[p]), car_sim_select(0);
    was = local_seen(p) ? was | bit : was & ~bit;
  }
  /* Drift-free clamped fractional accumulator for Local Multi / NPC Versus:
   * - Avoids integer rounding jitter around 25 ms (67% slowdown vs 133% speed-up) on 60 Hz VSync handhelds/consoles.
   * - Caps catch-up at 2 steps and drops excess debt after any heavy frame so the race never speeds up beyond 100%. */
  static float local_acc = 0.0f;
  int steps;
  if (G.local_paused || G.local_phase == 5 || freecam_frozen()) {
    local_acc = 0.0f;
    steps = 0;
  } else if (G.race_frames < 2) {
    local_acc = 0.0f;
    steps = 1;
  } else {
    float cdt = dt < 0.0f ? 0.0f : dt > 0.05f ? 0.05f : dt;
    const car_lab_cfg *lab = car_lab_get();
    float spd_mul = lab->active ? lab->sim_speed : 1.0f;
    int fast = disp_dt < 0.9f / 60.0f;
    local_acc += cdt * 60.0f * spd_mul;
    steps = (int)(local_acc + (spd_mul < 0.95f ? 0.0f : 0.15f));
    if (steps < 1 && !fast && spd_mul >= 0.95f) steps = 1;
    if (steps > 2) {
      steps = 2;
      local_acc = 0.0f;
    } else {
      local_acc -= (float)steps;
      if (local_acc < -0.5f) local_acc = -0.5f;
      if (local_acc > 1.25f) local_acc = 1.25f;
    }
  }

  { /* test: MT3DX_BENCH_FAST=n runs n steps a picture (a CPU benchmark faster than the clock) */
    static int fast = -1;
    if (fast < 0) fast = getenv("MT3DX_BENCH_FAST") ? atoi(getenv("MT3DX_BENCH_FAST")) : 0;
    if (fast > 0 && steps > 0) steps = fast;
  }

  /* Optional headless pause test hook: MT3DX_PAUSE_TEST=<1..4> pauses as that player after 60 ticks; <1..4>:<k> then decides k once (0 CONTINUE,
   * 1 RESTART, 2 EXIT), 0:<k> after the race (0 NEW RACE) */
  static int pause_chosen, pause_held;
  if (getenv("MT3DX_PAUSE_TEST") && strchr(getenv("MT3DX_PAUSE_TEST"), ':') && !pause_chosen && (G.local_paused || G.local_phase == 5) && ++pause_held > 60)
    pause_chosen = 1, menu_pause_choose(&G.menu, atoi(strchr(getenv("MT3DX_PAUSE_TEST"), ':') + 1));
  if (getenv("MT3DX_PAUSE_TEST") && *getenv("MT3DX_PAUSE_TEST") != '0' && !pause_chosen && !G.local_paused && G.local_phase == 4 && G.race_frames >= 60) {
    int by = atoi(getenv("MT3DX_PAUSE_TEST"));
    if (by < 1 || by > 4) by = 1;
    G.local_paused = 1;
    G.local_pause_by = by;
    menu_pause_open_local(&G.menu, 0, by);
    snd_quiet();
    steps = 0;
  }

  int autodrive = getenv("MT3DX_AUTODRIVE") != NULL;
  for (int p = 0; p < G.local_n; ++p) {
    if (G.local_hud[p].pause_pressed && !G.local_paused && G.local_phase == 4) {
      G.local_hud[p].pause_pressed = 0;
      G.local_paused = 1;
      G.local_pause_by = p + 1;
      menu_pause_open_local(&G.menu, 0, G.local_pause_by);
      snd_quiet();
      steps = 0;
    }
    if (G.local_hud[p].camera_pressed) {
      G.local_hud[p].camera_pressed = 0;
      G.local_cam[p] = (G.local_cam[p] + 1) % CAM_CYCLE_COUNT;
      car_sim_select(p);
      car_view(CAM_CYCLE_VIEW[G.local_cam[p]]);
      if (G.local_full_1p || p == 0) cam_toast_show(G.local_cam[p]);
    }
    if (G.local_hud[p].trans_pressed) {
      G.local_hud[p].trans_pressed = 0;
      G.local_menu[p].manual ^= 1;
      car_sim_select(p);
      car_set_manual(&G.local_car[p], G.local_menu[p].manual);
    }
  }

  /* Step all N physics instances in lockstep at 60 Hz (human or Tactical Battle AI per seat!) */
  double bench_t0 = now_ms();
  int any_cpu = 0;
  for (int p = 0; p < G.local_n; ++p) any_cpu |= G.local_cpu[p] != 0;
  any_cpu |= tr_on(); /* (a test: CPUs drive for the people too) */
  for (int s = 0; s < steps; ++s) {
    /* Gather curve-invariant road-space snapshot of all racers + all seats' COtherGen highway traffic once per tick */
    car_road_info roads[CAR_VERSUS_MAX];
    car_ai_obs obs[CAR_AI_MAX_OBS];
    int n_obs = 0;
    if (any_cpu) {
      for (int q = 0; q < G.local_n; ++q) {
        car_sim_select(q);
        if (G.local_cpu[q] || tr_on() || (q == 0 && freecam_auto() == FC_AUTO_CPU)) car_read_road(&roads[q]);
        else roads[q].valid = car_road_own(&roads[q].odo, &roads[q].sx); /* (nobody looks ahead for a person) */
        if (roads[q].valid && n_obs < CAR_AI_MAX_OBS) {
          obs[n_obs].odo = roads[q].odo;
          obs[n_obs].sx = roads[q].sx;
          obs[n_obs].speed_mps = G.local_car[q].speed > 0.0f ? hypotf(G.local_car[q].speed, G.local_car[q].phys.lat) : 0.0f; /* (the way it goes: ai_step) */
          obs[n_obs].half_w_mm = 940.0f;
          obs[n_obs].len_mm = 4600.0f;
          obs[n_obs].kind = 1;
          obs[n_obs].seat = q;
          obs[n_obs].team = G.local_team[q];
          n_obs++;
        }
        if (G.local_n > 4) continue; /* (a big race: each driver sees its own copy's traffic, the only one it can hit) */
        car_ai_obs tmp[CAR_TRAFFIC];
        int nt = car_read_traffic_road(tmp, CAR_TRAFFIC);
        for (int ti = 0; ti < nt && n_obs < CAR_AI_MAX_OBS; ++ti) {
          int dup = 0;
          for (int k = 0; k < n_obs; ++k) {
            if (obs[k].kind == 0 && fabsf(obs[k].odo - tmp[ti].odo) < 1800.0f && fabsf(obs[k].sx - tmp[ti].sx) < 900.0f) {
              dup = 1;
              break;
            }
          }
          if (!dup) obs[n_obs++] = tmp[ti];
        }
      }
    }
    for (int p = 0; p < G.local_n; ++p) {
      car_sim_select(p);
      car_input in;
      const int fc_cpu = p == 0 && freecam_auto() == FC_AUTO_CPU; /* (the Free Cam's AUTO: CPU drives seat 0 on its own slot) */
      if (G.local_cpu[p] || fc_cpu || tr_on()) {
        ai_slot *slot = fc_cpu ? &G.fc_ai : &G.local_ai[p];
        if (fc_cpu && G.fc_ai_diff != freecam_cpu_diff()) {
          G.fc_ai_diff = freecam_cpu_diff();
          ai_reset(&G.fc_ai, 0, G.fc_ai_diff, (unsigned)time(NULL) ^ 0xFC0A1u);
          G.fc_gas = 0.0f;
        }
        slot->team = G.local_team[p];
        slot->behind_m = 0.0f;
        for (int q = 0; G.local_ai_boost && q < G.local_n; ++q) { /* (the nearest player, not one of its team) */
          const float m = G.local_car[p].race.remain - G.local_car[q].race.remain;
          if (q != p && !(G.local_teams && G.local_team[q] == G.local_team[p]) && (!G.local_cpu[q] || (G.local_npc_mode && q == 0)) && (slot->behind_m == 0.0f || fabsf(m) < fabsf(slot->behind_m))) slot->behind_m = m;
        }
        const int n_own = G.local_n > 4 ? car_read_traffic_road(obs + n_obs, CAR_AI_MAX_OBS - n_obs) : 0;
        ai_step(slot, &G.local_car[p], &roads[p], obs, n_obs + n_own, &in);
        if (fc_cpu) { /* (the gas eased, as in a race of one's own) */
          G.fc_gas += fminf(0.05f, fmaxf(-0.1f, in.throttle - G.fc_gas));
          in.throttle = G.fc_gas;
        }
        if (p > 0) G.local_car[p].impact = 0.0f; /* snd_update clears P1's impact; clear P2-P4 after AI reads it */
        car_set_ai_pilot(1);
      } else {
        car_set_ai_pilot(0);
        G.local_hud[p].kb = G.local_kb[p];
        G.local_hud[p].tilt = G.tilt;
        if (autodrive) G.local_hud[p].kb |= HUD_KB_ACCEL;
        G.local_hud[p].ax_steer = bind_axis_value(BA_STEER, G.local_hud[p].ax_raw);
        G.local_hud[p].ax_gas = bind_axis_value(BA_GAS, G.local_hud[p].ax_raw);
        G.local_hud[p].ax_brake = bind_axis_value(BA_BRAKE, G.local_hud[p].ax_raw);
        hud_input(&G.local_hud[p], &in);
        if (p == 0 && freecam_active()) memset(&in, 0, sizeof in); /* (the pad and keys fly the camera) */
      }
      G.local_last_in[p] = in;
      steer_options();
      car_shake(G.menu.cam_shake);
      car_autopilot(p == 0 && freecam_auto() == FC_AUTO_PILOT);
      car_unseen(!local_seen(p));
      car_update(&G.local_car[p], &in);
      car_unseen(0);
      run_step(p, car_pack(G.local_pack[p]), G.local_car[p].body, 1.0f / 60.0f, 0, &G.local_car[p].foot);
      G.local_car[p].lamp_tick++;
      junction_step_slot(p, &G.local_car[p].race, G.local_car[p].race.play_state == 2 && G.local_car[p].race.countdown <= 0.0f);
      haptic_set_levels(G.menu.rum);
      if (!G.local_cpu[p])
        haptic_step_p(p, &G.local_car[p], G.local_car[p].race.play_state == 2 && G.local_car[p].race.countdown <= 0.0f && !G.local_car[p].race.over);
    }
    pace_step();
    car_sim_select(0);
    car_traffic_share();
#ifndef FURA_LITE
    if (G.menu.replay_on && G.local_n <= 4 && freecam_local_ok() && !G.local_paused && !freecam_active()) replay_record(&G.local_car[0]);
#endif
    G.race_frames++;
    bench_step(&G.local_car[0].race);
    /* Optional benchmark telemetry log every 5 s when MT3DX_AI_LOG is set */
    int bench_end = 0; /* test: MT3DX_BENCH_FAST leaves when every car is in, or after MT3DX_BENCH_SECS of race */
    if (getenv("MT3DX_BENCH_FAST")) {
      bench_end = getenv("MT3DX_BENCH_SECS") && G.race_frames >= 60 * atoi(getenv("MT3DX_BENCH_SECS"));
      int in = 0;
      for (int p = 0; p < G.local_n; ++p) in += G.local_car[p].race.over != 0;
      bench_end |= in == G.local_n;
    }
    if (getenv("MT3DX_AI_LOG") && G.race_frames > 0 && (bench_end || G.race_frames % 300 == 0)) {
      for (int p = 0; p < G.local_n; ++p)
        if (G.local_cpu[p] && G.local_ai[p].ticks > 0)
          fprintf(stderr, "ai_bench t=%ds seat=%dP diff=%s style=%s avg=%.1f peak=%.1f cur=%.1f rem=%.0fm rank=%d barrier=%d hits=%d rivals=%d push=%.1f/%.1fs wall=%d esc=%d st=%.3f revs=%d pass=%d block=%d lean=%d touch=%d rbrake=%.1fs rough=%.2f wild=%.2f gas=%.1f tune=%d+%d%s\n",
                  G.race_frames / 60, p + 1, ai_diff_name(G.local_ai[p].diff), ai_style_name(&G.local_ai[p]),
                  (double)(G.local_ai[p].speed_sum / (float)G.local_ai[p].ticks) * 3.6,
                  (double)G.local_ai[p].speed_peak * 3.6,
                  (double)fabsf(car_kmh(&G.local_car[p])), (double)G.local_car[p].race.remain,
                  G.local_car[p].race.vs_place > 0 ? G.local_car[p].race.vs_place : G.local_car[p].race.vs_rank + 1,
                  G.local_ai[p].barrier_hits, G.local_ai[p].traffic_hits, G.local_ai[p].rival_hits,
                  (double)G.local_ai[p].push_max / 60.0, (double)G.local_ai[p].push_total / 60.0, G.local_ai[p].wall_ticks, G.local_ai[p].escape_count,
                  (double)(G.local_ai[p].steer_abs_sum / (float)G.local_ai[p].ticks), G.local_ai[p].steer_revs,
                  G.local_ai[p].passes, G.local_ai[p].blocks, G.local_ai[p].leans, G.local_ai[p].touches, (double)G.local_ai[p].rival_brake / 60.0,
                  (double)G.local_ai[p].rough, (double)G.local_ai[p].wild,
                  100.0 * G.local_ai[p].gas_ticks / G.local_ai[p].ticks, G.local_power[p], G.local_handling[p], team_note(p));
    }
    if (bench_end) exit(0);
    /* Local Match / NPC Versus race sound cues (countdown 3-2-1-GO, timer ticks, TIME EXTEND, route signs) */
    if (G.local_phase == 4 && !G.local_paused) {
      car_race *lr = &G.local_car[0].race;
      if (lr->extended > 0 && !car_timer_off()) {
        snd_menu(SND_TIME_EXTEND);
        for (int p = 0; p < local_views(); ++p) {
          hud_set_slot(p);
          hud_time_extend(G.local_car[p].race.total);
        }
        hud_set_slot(0);
      }
      for (int p = 0; p < G.local_n; ++p) G.local_car[p].race.extended = 0;
      int left = (int)lr->time_left;
      if (left < G.time_shown && left <= 9 && lr->state != CAR_RACE_GOAL && !car_timer_off())
        snd_menu(left >= 5 ? SND_TIME_COUNT : SND_TIME_COUNT_LAST);
      G.time_shown = left;
      int count = lr->countdown > 0.0f ? (int)(lr->countdown + 1.0f / 12.0f) : 0;
      if (count != G.count_shown && count <= 2) snd_menu(count ? SND_START321 : SND_START_GO);
      G.count_shown = count;
      int sign = lr->state == CAR_RACE_RUN ? lr->sign : 0;
      if (sign != G.sign) {
        G.sign = sign;
        G.sign_t = 0;
      }
      /* Mute turn-sign chimes in multi-viewport split-screen so out-of-sync corners never clash;
       * keep them active in 1P Full-Screen NPC Versus (G.local_full_1p). */
      if (G.local_full_1p && G.sign > 0 && G.sign <= HUD_SIGNS && G.sign_t <= 0) {
        snd_menu(hud_sign_blinks(G.sign) ? SND_TURN2 : G.sign >= 12 ? SND_TURN3 : SND_TURN);
        G.sign_t = hud_sign_blinks(G.sign) ? 20 : 1 << 30;
      }
      G.sign_t--;
    }
    /* Per-seat arcade finish trigger & 60 Hz placement animation (1st/4, 2nd/4, etc.) */
    if (G.local_phase == 4 && !G.local_paused) {
      for (int p = 0; p < G.local_n; ++p) {
        if (G.local_car[p].race.over && !G.local_menu[p].finish) {
          int goal = G.local_car[p].race.state == CAR_RACE_GOAL;
          const int place = local_place(p);
          menu_finish_open(&G.local_menu[p], goal, NULL);
          menu_finish_vs(&G.local_menu[p], place, G.local_n, !goal);
        }
        if (G.local_menu[p].finish > 0 && G.local_menu[p].finish < 600) G.local_menu[p].finish++;
      }
      int done = G.local_full_1p && !local_watch() ? (G.local_car[0].race.over != 0) : 1;
      if (!G.local_full_1p || local_watch())
        for (int p = 0; p < G.local_n; ++p) done &= G.local_car[p].race.over != 0;
      /* Delay ~4.5 s (270 ticks = 1.5 s HUD-hidden coast + 3.0 s 1st/4..4th/4 placement celebration) before Continue? menu */
#ifndef FURA_LITE
      if (done && !G.local_over_frames)
        for (int p = 0; p < G.local_n; ++p) G.local_left[p] = G.local_car[p].race.remain;
      const menu_standing *res = &G.local_result;
      const int stay = res->n ? LOCAL_FINISH + menu_standing_stay(res) : LOCAL_FINISH + 1000; /* (its length once it is open) */
      if (local_result_page() && res->n) {
        if (G.local_over_frames == LOCAL_FINISH + MENU_STANDING_STAMP) snd_menu(SND_CUTIN2);
        if (G.local_load_skip) { /* (first to its end, then on) */
          const int in = LOCAL_FINISH + menu_standing_in(res);
          G.local_over_frames = G.local_over_frames < in ? in : stay;
        }
      }
      G.local_load_skip = 0;
#else
      const int stay = 270;
#endif
      if (done && ++G.local_over_frames >= stay) {
        G.local_phase = 5;
        menu_pause_open_local(&G.menu, 1, 0);
        snd_quiet();
      }
    }
  }

  /* Audio: in 1P Full-Screen NPC Versus drive P1 only; in 2P-4P split-screen give every
   * viewport its own engine, gear shift, turbo, blow-off valve, backfire & rev tone with stereo pan. */
  if (G.local_paused || G.local_phase == 5 || freecam_frozen()) {
    snd_quiet(); /* (a frozen Free Cam scene: nothing but the music) */
#ifndef FURA_LITE
  } else if (G.local_full_1p || G.local_n <= 1) {
    local_sounds(dt);
#else
  } else if (G.local_full_1p || G.local_n <= 1) {
    snd_split_clear();
    snd_car_mute(local_silent(0));
    snd_update(&G.local_car[0], &G.local_last_in[0], dt);
#endif
  } else {
    static const float PAN2[2] = { -0.55f, 0.55f };
    static const float PAN3[3] = { -0.50f, 0.50f, 0.0f };
    static const float PAN4[4] = { -0.50f, 0.50f, -0.50f, 0.50f };
    const int heard = local_views(); /* (a car without a view is not heard) */
    const float *pans = heard == 2 ? PAN2 : heard == 3 ? PAN3 : PAN4;
    float base_gain = 1.0f / sqrtf((float)heard);
    int any_human = 0;
    for (int p = 0; p < G.local_n; ++p) if (!G.local_cpu[p]) any_human = 1;
    snd_car_mute(0);
    for (int p = 0; p < heard; ++p)
      snd_update_p(p, &G.local_car[p], &G.local_last_in[p], dt, pans[p], local_silent(p) ? 0.0f : any_human && G.local_cpu[p] ? base_gain * 0.55f : base_gain);
  }

  /* Render 2P/3P/4P split-screen viewports */
  double bench_t1 = now_ms();
  G.rp.time += dt;
  liv_frame();
  if (G.local_npc_mode) livery_make(G.local_pack[0], G.local_dress[0].aero, G.local_paint[0], G.local_dress[0].vinyl, G.local_dress[0].bonnet, G.menu.livery[G.menu.maker][menu_slot(&G.menu)], 0); /* (1P's garage car) */
  if (!G.arrow_table_ready) {
    for (int i = 0; i < G.n_arrows; ++i)
      for (int id = 1; id < CAR_JCT_BLOCKS; ++id) {
        const char *name = car_jct_block_name(id);
        if (name && same_name(G.arrow_names[i], name)) G.arrow_switched[i] = 1;
      }
    G.arrow_table_ready = 1;
  }

#ifndef FURA_LITE
  showcase_world();
#endif
  const int only = G.local_full_1p ? freecam_car() : 0; /* (the Free Cam's: the followed car's traffic and rivals) */
  int n_views = G.local_full_1p ? only + 1 : local_views();
#ifndef FURA_LITE
  if (local_result_on() && G.local_result.n && menu_standing_covers(&G.local_result)) n_views = only; /* (the result page lies over the race: nothing of it is drawn) */
#endif
  float orig_edge = G.edge;
  GLint screen_fb = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &screen_fb);

  /* RESOLUTION SCALE and the frame rate's steps: every view's 3D first, each into a corner of its own full-size target (a new share makes
   * nothing again), then all of them with their HUDs in one go on the screen */
  const float share = render_hq_share();
  G.rp.draws = G.rp.triangles = G.rp.new_chunks = 0;
  mat4 views[4], projs[4];
  int small = share < 0.995f && n_views - only <= 4 && render_stretch(0, 0, 0);
  for (int p = only; small && p < n_views; ++p) {
    int x, y, w = G.fb_w, h = G.fb_h, rot = 0;
    if (!G.local_full_1p) split_viewport_ex(n_views, p, G.menu.local_tabletop, G.fb_w, G.fb_h, &x, &y, &w, &h, &rot);
    if (rot == 90 || rot == -90) { const int t = w; w = h, h = t; }
    if (!local_vp_begin(4 + p - only, w, h)) { small = 0; break; }
    glViewport(0, 0, share_px(w, share), share_px(h, share));
    local_draw_view(p, share_px(w, share), share_px(h, share), &views[p - only], &projs[p - only]);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)screen_fb);
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, G.fb_w, G.fb_h);
  glClearColor(0, 0, 0, 1);
  glDepthMask(GL_TRUE);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

  for (int p = only; p < n_views; ++p) {
    int vx = 0, vy = 0, vw = G.fb_w, vh = G.fb_h, rot = 0;
    if (!G.local_full_1p) split_viewport_ex(n_views, p, G.menu.local_tabletop, G.fb_w, G.fb_h, &vx, &vy, &vw, &vh, &rot);
    int rw = (rot == 90 || rot == -90) ? vh : vw;
    int rh = (rot == 90 || rot == -90) ? vw : vh;
    int use_fbo = (!G.local_full_1p && rot != 0) && local_vp_begin(p, rw, rh);
    int rv_w = use_fbo ? rw : vw;
    int rv_h = use_fbo ? rh : vh;
    if (!use_fbo) {
      glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)screen_fb);
      glViewport(vx, vy, vw, vh);
      if (!G.local_full_1p) { glEnable(GL_SCISSOR_TEST); glScissor(vx, vy, vw, vh); }
    }
    const int fc = freecam_active() && p == freecam_car();
    const car_state *c = &G.local_car[p];
    mat4 view, proj;
    if (small) {
      const int t = 4 + p - only;
      view = views[p - only], proj = projs[p - only];
      /* (half a pixel short of its edge: nothing from outside it) */
      render_stretch(LOCAL_VP[t].tex, ((float)share_px(rv_w, share) - 0.5f) / (float)LOCAL_VP[t].w, ((float)share_px(rv_h, share) - 0.5f) / (float)LOCAL_VP[t].h);
      render_blend_pass(0);
    } else local_draw_view(p, rv_w, rv_h, &view, &proj);

    /* Original full arcade Versus HUD inside EVERY viewport (1P full-screen AND 2P/3P/4P split-screen):
     * car's own dials, minimap, timer, shift gate, rank & distance left, rival advantage boxes,
     * floating 3D rival markers, countdown 3..2..1..GO, and junction arrows! */
    float v_edge = ((float)rv_w * 768.0f / (float)rv_h - 1024.0f) * 0.5f;
    if (v_edge > -1.0f && v_edge < 1.0f) v_edge = 0.0f;
    anm_view(v_edge);
    hud_wide(v_edge, G.local_full_1p ? (v_edge > 0 ? 1.2f : 1.0f) : local_key_k(rv_w, rv_h, n_views));
    hud_set_slot(p);
    if (fc && freecam_hud()) hud_set_meter(0), hud_set_car(G.local_pack[p], G.track_zone == 1); /* (loaded once: only the views' cars have theirs from the start) */
    hud_set_tune(G.local_hp[p], car_tune_grade(G.local_power[p], G.local_handling[p]));
    hud_set_class(G.local_npc_mode && p == 0 ? G.menu.class_car[G.menu.maker][menu_slot(&G.menu)] : 0);
    if (G.local_npc_mode && p == 0) {
      hud_set_card(menu_title(&G.menu), G.menu.name);
    } else {
      short nm[5];
      char tag[12];
      snprintf(tag, sizeof tag, G.local_cpu[p] ? "CPU%d" : "%dP", p + 1);
      menu_name_glyphs(nm, tag);
      hud_set_card(1, nm);
    }
    hud_vs_box boxes[HUD_VS_BOXES];
    int nb = 0, mates;
    int pick[HUD_VS_BOXES] = { 0, 1, 2 }; /* (of the others) */
    const int n_pick = local_boxes(p, c, pick, &mates);
    for (int i = 0; i < n_pick; ++i) {
      const int q = pick[i] < p ? pick[i] : pick[i] + 1;
      const cardb_car *rc = &CARDB_CARS[G.local_menu[q].maker][G.local_menu[q].car];
      char tag[16];
      snprintf(tag, sizeof tag, G.local_cpu[q] ? "CPU%d" : "%dP", q + 1);
      memset(&boxes[nb], 0, sizeof boxes[nb]);
      menu_name_glyphs(boxes[nb].name, tag);
      boxes[nb].title = 1;
      boxes[nb].plate = rc->plate;
      boxes[nb].hp = G.local_hp[q];
      boxes[nb].grade = car_tune_grade(G.local_power[q], G.local_handling[q]);
      boxes[nb].power = G.local_power[q];
      boxes[nb].handling = G.local_handling[q];
      boxes[nb].seat = q;
      boxes[nb].rival = pick[i];
      if (G.local_n > 4 || G.local_teams) {
        unsigned char mate[CAR_OTHERS];
        for (int k = 0; k < G.local_n - 1 && k < CAR_OTHERS; ++k) mate[k] = G.local_teams && G.local_team[k < p ? k : k + 1] == G.local_team[p];
        big_label(c->race.vs_gap, c->race.vs_on, mate, G.local_n - 1, pick[i], boxes[nb].label);
        if (mates && i == n_pick - 1) snprintf(boxes[nb].label, sizeof boxes[nb].label, "TEAM");
        boxes[nb].team = G.local_team[q];
      }
      nb++;
    }
    hud_set_vs(boxes, nb, G.local_n);
#ifndef FURA_LITE
    hud_board board = { .n = G.local_n, .me = p, .you = G.local_npc_mode && !p, .small = n_views - only > 2 };
    for (int k = 0; k < G.local_n; ++k) board.cpu[k] = G.local_cpu[k] != 0 && !(G.local_npc_mode && !k), board.team[k] = (unsigned char)G.local_team[k];
    hud_set_board(&board);
    if (G.local_teams) {
      hud_vs_teams t = { .n = G.local_teams, .me = G.local_team[p], .first_car = G.local_first_car };
      int place[CAR_VERSUS_MAX];
      local_team_rank(place, t.order, t.score);
      for (int k = 0; k < G.local_n - 1; ++k) t.other[k] = G.local_team[k < p ? k : k + 1];
      hud_set_vs_teams(&t);
    }
#endif
    G.local_hud[p].screen_w = 1024.0f;
    G.local_hud[p].screen_h = 768.0f;
    hud_rival_view(view.m, proj.m);
#ifndef FURA_LITE
    if (fc) showcase_draw(c, &G.local_menu[p], rv_w, rv_h);
#endif
    if (fc) freecam_capture(dt);
    if (fc && !freecam_hud()) {
      if (freecam_input()) freecam_draw();
    } else if (c->cinematic) { /* (nothing but SHOWCASE) */
    } else if (c->race.state == CAR_RACE_RUN && !G.local_menu[p].finish) {
      hud_draw(&G.local_hud[p], c, &G.local_last_in[p], G.fps);
    } else {
      menu_wide(v_edge);
      menu_finish_draw(&G.local_menu[p]);
    }
    if (fc && freecam_hud() && freecam_input()) freecam_draw(); /* (a spectator's row of buttons) */

#ifndef FURA_LITE
    if (!fc) showcase_draw(c, &G.local_menu[p], rv_w, rv_h);
#endif

    /* Subtle colored player badge at top-center in split-screen (offset clear of Tabletop center || Pause button) */
    if (!G.local_full_1p) {
      const float *col = LOCAL_PCOL[p & 3];
      char ptag[16];
      if (G.local_cpu[p]) snprintf(ptag, sizeof ptag, "%dP CPU", p + 1);
      else snprintf(ptag, sizeof ptag, "%dP", p + 1);
      float bw = G.local_cpu[p] ? 68.0f : 38.0f, bh = 20.0f;
#ifndef FURA_LITE
      float team_col[3];
      if (G.local_teams) { /* (its team's colour and letter) */
        for (int k = 0; k < 3; ++k) team_col[k] = (float)(BIG_TEAM_DARK[G.local_team[p]] >> (16 - 8 * k) & 255) / 255.0f;
        col = team_col;
        snprintf(ptag, sizeof ptag, "%c  %dP%s", 'A' + G.local_team[p] - 1, p + 1, G.local_cpu[p] ? " CPU" : "");
        bw += 24.0f;
      }
#endif
      float bx = 0.5f * ((float)rv_w - bw);
      if (G.menu.local_tabletop && (n_views == 2 || (n_views == 3 && p == 2)))
        bx = 0.5f * (float)rv_w + 44.0f;
      hud_ui_begin_px((float)rv_w, (float)rv_h);
      hud_ui_rrect(bx, 6.0f, bw, bh, 4.0f, col[0], col[1], col[2], 0.88f);
      hud_ui_text(ptag, bx + 0.5f * (bw - hud_ui_text_width(ptag, 1.7f)), 10.0f, 1.7f, 1, 1, 1, 1);
      hud_ui_end();
    }

    if (use_fbo) local_vp_blit(p, screen_fb, vx, vy, vw, vh, rot);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)screen_fb);
  hud_set_slot(0);
  anm_view(orig_edge);
  hud_wide(orig_edge, orig_edge > 0 ? 1.2f : 1.0f);

  /* Restore full framebuffer and draw clean viewport dividers (split-screen only) */
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, G.fb_w, G.fb_h);
  if (!G.local_full_1p) {
    hud_ui_begin_px((float)G.fb_w, (float)G.fb_h);
    float fw = (float)G.fb_w, fh = (float)G.fb_h;
    if (n_views <= 2) {
      hud_ui_rect(0.5f * fw - 1.5f, 0, 3.0f, fh, 0.05f, 0.05f, 0.08f, 1.0f);
    } else {
      hud_ui_rect(0, 0.5f * fh - 1.5f, fw, 3.0f, 0.05f, 0.05f, 0.08f, 1.0f);
      if (n_views == 4) {
        hud_ui_rect(0.5f * fw - 1.5f, 0, 3.0f, fh, 0.05f, 0.05f, 0.08f, 1.0f);
      } else if (G.menu.local_tabletop) {
        /* 3P Tabletop: top single centered viewport, bottom two split at 0.5*fw */
        hud_ui_rect(0.25f * fw - 1.5f, 0, 3.0f, 0.5f * fh, 0.05f, 0.05f, 0.08f, 1.0f);
        hud_ui_rect(0.75f * fw - 1.5f, 0, 3.0f, 0.5f * fh, 0.05f, 0.05f, 0.08f, 1.0f);
        hud_ui_rect(0.5f * fw - 1.5f, 0.5f * fh, 3.0f, 0.5f * fh, 0.05f, 0.05f, 0.08f, 1.0f);
      } else {
        /* 3P Standard: top two split at 0.5*fw, bottom single centered viewport */
        hud_ui_rect(0.5f * fw - 1.5f, 0, 3.0f, 0.5f * fh, 0.05f, 0.05f, 0.08f, 1.0f);
        hud_ui_rect(0.25f * fw - 1.5f, 0.5f * fh, 3.0f, 0.5f * fh, 0.05f, 0.05f, 0.08f, 1.0f);
        hud_ui_rect(0.75f * fw - 1.5f, 0.5f * fh, 3.0f, 0.5f * fh, 0.05f, 0.05f, 0.08f, 1.0f);
      }
    }
    /* Shared Tabletop center || Pause button (reachable by all players without stealing corner space) */
    if (G.menu.local_tabletop && !G.local_paused && G.local_phase == 4) {
      float mdim = fw < fh ? fw : fh;
      float btn = mdim * 0.068f;
      if (btn < 40.0f) btn = 40.0f;
      if (btn > 58.0f) btn = 58.0f;
      float bx = 0.5f * (fw - btn), by = 0.5f * (fh - btn);
      hud_ui_rrect(bx, by, btn, btn, 8.0f, 0.06f, 0.08f, 0.12f, 0.88f);
      hud_ui_srrect(bx, by, btn, btn, 8.0f, 2.0f, 0.25f, 0.92f, 0.45f, 0.95f);
      float bar_w = btn * 0.14f, bar_h = btn * 0.48f, gap = btn * 0.14f;
      hud_ui_rect(0.5f * fw - gap * 0.5f - bar_w, 0.5f * (fh - bar_h), bar_w, bar_h, 1, 1, 1, 0.95f);
      hud_ui_rect(0.5f * fw + gap * 0.5f, 0.5f * (fh - bar_h), bar_w, bar_h, 1, 1, 1, 0.95f);
    }
    hud_ui_end();
  }

#ifndef FURA_LITE
  if (local_result_on()) local_draw_result();
#endif
  /* Authentic arcade Pause / Post-Race Continue? spinning-disc dialog (shared across viewports) */
  if (G.local_paused || G.local_phase == 5) {
    anm_view(orig_edge);
    menu_wide(orig_edge);
    menu_pause_draw(&G.menu);
  }
  double bench_t2 = now_ms();
  if (!G.local_paused && G.local_phase == 4) {
    bench_record(dt, steps, bench_t1 - bench_t0, bench_t2 - bench_t1);
    gov_frame(dt > 1.25f / 60.0f && !G.rp.new_chunks, 1);
  }
}

static void local_mp_frame(float dt, double frame_start) {
  if (G.local_phase >= 1 && G.local_phase <= 3) {
    local_menu_frame(dt, frame_start);
    if (G.local_phase == 3) { /* (the race's cars and course are known: they load while the tuning is chosen) */
      local_load_wants();
      G.load_hurry = G.load_wait = 0;
      if (!G.loader) load_step(frame_start);
    }
  } else if (G.local_phase == 6) local_load_frame(dt, frame_start);
  else if (G.local_phase == 4 || G.local_phase == 5) local_race_frame(dt);
}

/* Headless test hook: MT3DX_LOCAL_TEST="<2|3|4>:<playtype|setup|car|map|tune|race>" */
static void local_test_open(const char *e);
static void local_test_check(void) {
  static int done;
  if (done) return;
  const char *e = getenv("MT3DX_LOCAL_TEST");
  if (!e || !*e) { done = 1; return; }
  if (!G.in_menu || menu_booting(&G.menu) || G.menu.screen < MENU_SAVE) return;
  done = 1;
  local_test_open(e);
}
static void local_test_open(const char *e) {
  int n = atoi(e);
  if (n < 2) n = 2;
  if (n > car_versus_max()) n = car_versus_max();
  const char *mode = strchr(e, ':') ? strchr(e, ':') + 1 : "race";
  G.menu.local_players = n - 2;
  if (test_env("LOCAL_TABLETOP")) G.menu.local_tabletop = atoi(test_env("LOCAL_TABLETOP")) != 0;
  if (test_env("LOCAL_AUTOGAS")) G.menu.local_auto_gas = atoi(test_env("LOCAL_AUTOGAS")) != 0;
  if (test_env("LOCAL_PICK")) G.menu.local_course = G.menu.local_cpu_cars = G.menu.npc_course = G.menu.npc_cars = !atoi(test_env("LOCAL_PICK")); /* (1: CHOOSE both) */
  G.local_fixed = G.local_stock = 1; /* (the same race as ever, unless asked) */
#ifndef FURA_LITE
  int teams = 0, first_car = 0, apart = 0;
  if (test_env("LOCAL_TEAMS")) { /* <teams>[:first][:apart] */
    const char *t = test_env("LOCAL_TEAMS");
    teams = atoi(t), first_car = strstr(t, ":first") != NULL, apart = strstr(t, ":apart") != NULL;
  }
  for (int k = 0; k < 2; ++k) G.menu.crowd[k].teams = teams, G.menu.crowd[k].first_car = first_car, G.menu.crowd[k].apart = apart;
  if (test_env("LOCAL_GRID")) G.local_fixed = !atoi(test_env("LOCAL_GRID"));
  if (test_env("LOCAL_PARTS")) G.local_stock = !atoi(test_env("LOCAL_PARTS"));
#endif
  if (!strcmp(mode, "playtype")) {
    menu_local_play_type_open(&G.menu, 1);
    return;
  }
  if (!strcmp(mode, "setup")) {
    G.menu.local_humans = test_env("LOCAL_HUMANS") ? atoi(test_env("LOCAL_HUMANS")) : 1;
    for (int p = 0; p < 12; ++p) G.menu.local_ai_diff[p] = AI_HARD + p % 4;
    menu_local_setup_open(&G.menu);
    return;
  }
  if (!strcmp(mode, "npc_setup")) {
    G.menu.npc_rivals = n - 2;
    for (int p = 0; p < 12; ++p) G.menu.npc_diff[p] = AI_HARD + p % 4;
    menu_npc_vs_open(&G.menu);
    return;
  }
  if (!strcmp(mode, "npc_race") || !strcmp(mode, "cpu_bench") || !strcmp(mode, "cpu_split") || !strcmp(mode, "watch")) {
    int bench = !strcmp(mode, "cpu_bench") || !strcmp(mode, "watch");
    int npc = !strcmp(mode, "npc_race");
    G.local_n = bench && n < 4 ? 4 : n;
    G.local_npc_mode = npc;
    G.local_full_1p = npc || (n > 4 && bench) || !strcmp(mode, "watch");
    const int hum = bench ? 0 : !strcmp(mode, "cpu_split") && test_env("LOCAL_HUMANS") ? atoi(test_env("LOCAL_HUMANS")) : 1;
    G.local_ai_boost = test_env("BENCH_BOOST") ? atoi(test_env("BENCH_BOOST")) : !bench;
    unsigned rng = 0x12345678u;
    unsigned char used[CARDB_MAKERS * CARDB_MAX_CARS] = { 0 };
    int ramp = test_env("BENCH_RAMP") ? atoi(test_env("BENCH_RAMP")) : 0;
    if (ramp < 0 || ramp >= MENU_VS_RAMPS) ramp = 0;
    G.local_ramp = ramp;
    G.local_course = VS_RAMP_COURSE[ramp];
    G.local_zone = test_env("BENCH_ZONE") && atoi(test_env("BENCH_ZONE")); /* (1: at night) */
    int BDIFF[4] = { AI_EASY, AI_NORMAL, AI_HARD, AI_ACE };
    if (test_env("BENCH_LEVELS")) sscanf(test_env("BENCH_LEVELS"), "%d,%d,%d,%d", &BDIFF[0], &BDIFF[1], &BDIFF[2], &BDIFF[3]); /* 0 EASY .. 4 ACE */
    int me = -1, base = 34; /* MT3DX_BENCH_ME=<level>[:<tune>]: NPC Versus with a CPU driver in the player's place, its tune (power + handling, 0 .. 34) */
    if (npc && test_env("BENCH_ME")) sscanf(test_env("BENCH_ME"), "%d:%d", &me, &base), BDIFF[0] = me;
    for (int p = 0; p < G.local_n; ++p) {
      G.local_cpu[p] = p >= hum || me >= 0;
      G.local_cpu_diff[p] = bench || test_env("BENCH_LEVELS") ? BDIFF[p & 3] : AI_HARD;
      if (npc && p == 0) {
        G.local_menu[0] = G.menu;
        G.local_menu[0].local_mp = 1;
        G.local_menu[0].local_seat = 0;
      } else {
        menu_local_init_seat(&G.local_menu[p], p, G.local_n);
      }
      if (G.local_cpu[p]) {
        int mk, ci, col, pw, hd;
        ai_pick_car(p, npc && !p ? AI_HARD : G.local_cpu_diff[p], G.local_ramp, npc ? base : -1, &rng, used, &mk, &ci, &col, &pw, &hd); /* (HARD: tuned as the player) */
        G.local_menu[p].maker = mk; G.local_menu[p].car = ci; G.local_menu[p].color = col;
        G.local_power[p] = pw; G.local_handling[p] = hd;
      } else if (!npc) {
        G.local_menu[p].maker = 2; G.local_menu[p].car = p; G.local_menu[p].color = 0;
      }
      if (test_env("LOCAL_MODS") && CARDLC_COUNT) G.local_menu[p].maker = CARDB_CUSTOM, G.local_menu[p].car = p % CARDLC_COUNT, G.local_menu[p].color = 0;
    }
#ifndef FURA_LITE
    local_team_up(teams, first_car, apart);
#endif
    if (test_env("LOCAL_LOAD")) { /* (1: with the loading page and the cars coming in) */
      local_load_open();
    } else local_dress_up(), local_race_start();
    return;
  }
  if (n > 4) n = 4;
  G.local_n = n;
  for (int p = 0; p < n; ++p) {
    menu_local_init_seat(&G.local_menu[p], p, n);
    /* Pick distinct iconic cars per seat for clear visual verification */
    static const int MK[4] = { 0, 1, 2, 3 };
    G.local_menu[p].maker = MK[p % 4];
    G.local_menu[p].car = 0;
    G.local_menu[p].color = p % 3;
    G.local_menu[p].tune_power[G.local_menu[p].maker][0] = (signed char)(14 + p * 3);
  }
  if (!strcmp(mode, "car")) {
    G.local_phase = 1;
    /* Show 4 distinct stages simultaneously in the 4P car-select test! */
    if (n >= 2) G.local_menu[1].screen = MENU_CAR, G.local_menu[1].sel = 0;
    if (n >= 3) G.local_menu[2].screen = MENU_COLOR, G.local_menu[2].sel = 1;
    if (n >= 4) G.local_menu[3].screen = MENU_VS_SEL, G.local_menu[3].sel_menu = 4, G.local_menu[3].sel = 1;
    return;
  }
  if (!strcmp(mode, "map")) {
    local_enter_map();
    for (int p = 0; p < n; ++p) G.local_menu[p].vs.item = (p * 2 + 1) % MENU_VS_CARDS;
    return;
  }
  if (!strcmp(mode, "tune")) {
    G.local_ramp = 0;
    G.local_course = VS_RAMP_COURSE[0];
    G.local_zone = 0;
    local_enter_tune();
    return;
  }
  /* race */
  G.local_ramp = 0;
  G.local_course = VS_RAMP_COURSE[0];
  G.local_zone = 0;
  local_dress_up();
  local_race_start();
}

#ifndef FURA_LITE
/* ---- the benchmark (EXTRAS, menu.c MENU_BENCHMARK; docs/features/BENCHMARK.md): three races driven by CPUs, the same cars on the same road each time, and a
 * report of them. G.menu is the run's own while it lasts: the player's is kept beside it and put back, and nothing is saved ---- */
static void (*sd_copy_out)(const char *path);
static void sd_caps(char *d, size_t n, const char *s);
static const char *const BENCH_WHAT[BENCH_SCENES] = { "Story episode 111, C1 at night, one view", "team battle on C1 by day, 2 teams, random parts, one view", "4 cars on the Wangan by day, 4 split views" };

static void bench_scene(int scene) {
  G_BENCH.scene = scene, G_BENCH.steps = G_BENCH.looked = G_BENCH.late = 0;
  G.menu = *G_BENCH.keep;
  menu_bench_rules(&G.menu, scene == BENCH_STORY);
  hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h);
  G.camera = 0, G.fc_ai_diff = -1, G.fc_gas = 0.0f;
  srand(BENCH_SEED);
  fprintf(stderr, "bench: %s\n", BENCH_ID[scene]);
  if (scene == BENCH_STORY) { /* (its second race, the longer one; it starts from its title page as ever) */
    G.story_race = 1;
    return;
  }
  const int ramp = scene == BENCH_TEAMS ? 0 : 4, most = car_versus_max();
  G.local_n = scene == BENCH_TEAMS ? (most < 12 ? most : 12) : 4;
  G.local_npc_mode = G.local_ai_boost = G.local_paused = G.local_zone = 0;
  G.local_full_1p = scene == BENCH_TEAMS;
  G.local_ramp = ramp;
  G.local_course = VS_RAMP_COURSE[ramp];
  unsigned rng = BENCH_SEED ^ (unsigned)(ramp * 997);
  unsigned char used[CARDB_MAKERS * CARDB_MAX_CARS] = { 0 };
  for (int p = 0; p < G.local_n; ++p) {
    menu_state *m = &G.local_menu[p];
    G.local_cpu[p] = 1;
    G.local_cpu_diff[p] = p % 4 < 2 ? AI_HARD : AI_ACE;
    menu_local_init_seat(m, p, G.local_n);
    ai_pick_car(p, G.local_cpu_diff[p], ramp, -1, &rng, used, &m->maker, &m->car, &m->color, &G.local_power[p], &G.local_handling[p]);
  }
  G.local_fixed = 1, G.local_stock = scene != BENCH_TEAMS;
  local_team_up(scene == BENCH_TEAMS ? 2 : 0, 0, 0);
  local_load_open();
}

static void bench_leave(void) { /* (whatever is on: a race, or its loading) */
  if (G.local_phase) {
    local_mp_exit();
    return;
  }
  if (!G.in_menu) {
    if (G.movie_len > 0) car_movie_end(), hud_demo_end(), G.movie_len = 0;
    car_cutin_stop();
    hud_story_cut_file(NULL);
    snd_quiet();
    car_set_ai_pilot(0);
    car_lab_reset();
    G.in_menu = 1;
  }
  car_carry_gear(0);
  G.paused = G.restart = G.story_race = 0;
}

static void bench_start(int how, float seconds) {
  if (!G_BENCH.s) G_BENCH.s = malloc(sizeof *G_BENCH.s * BENCH_ROOM);
  G_BENCH.keep = malloc(sizeof *G_BENCH.keep);
  if (!G_BENCH.s || !G_BENCH.keep) {
    free(G_BENCH.keep), G_BENCH.keep = NULL;
    snprintf(G.menu.bench_msg[0], sizeof G.menu.bench_msg[0], "NOT ENOUGH MEMORY");
    return;
  }
  *G_BENCH.keep = G.menu;
  G_BENCH.keep_level = G.gov_level, G_BENCH.keep_floor = G.gov_floor;
  if (G.console && !G.gov_fixed) G.gov_level = render_hq_level(0); /* (the picture as the settings have it, not as the last race left it) */
  G_BENCH.room = BENCH_ROOM, G_BENCH.n = G_BENCH.stop = 0;
  G_BENCH.len = seconds >= 1.0f ? (int)(seconds * 60.0f) : BENCH_STEPS;
  G_BENCH.ema_dt = G_BENCH.ema_phys = G_BENCH.ema_draw = G_BENCH.ema_swap = 0.0f;
  G_BENCH.on = how;
  bench_scene(0);
}

/* ---- the report ---- */
static void bench_say(const char *f, ...) {
  const size_t n = strlen(bench_text);
  va_list a;
  va_start(a, f);
  vsnprintf(bench_text + n, sizeof bench_text - n, f, a);
  va_end(a);
}
#if defined(__ANDROID__)
static const char *bench_prop(const char *name) {
  static char v[4][PROP_VALUE_MAX];
  static int i;
  char *s = v[++i & 3];
  if (__system_property_get(name, s) <= 0) s[0] = 0;
  return s;
}
#elif defined(__linux__)
static const char *bench_line(const char *path, const char *key) { /* the first line of a file that starts with key, what is after it */
  static char v[2][160];
  static int i;
  char *s = v[++i & 1];
  FILE *f = fopen(path, "r");
  int found = 0;
  while (f && !found && fgets(s, sizeof v[0], f)) found = !strncmp(s, key, strlen(key));
  if (f) fclose(f);
  if (!found) return "";
  s += strlen(key);
  while (*s == '"') s++;
  s[strcspn(s, "\"\n")] = 0;
  return s;
}
#endif
/* the machine, by its model alone: no serial number, name, address or path */
static void bench_device(void) {
  char chip[64] = "";
#if defined(__x86_64__) || defined(__i386__)
  unsigned r[12];
  int ok = 1;
  for (int i = 0; i < 3; ++i) ok &= __get_cpuid(0x80000002u + (unsigned)i, &r[4 * i], &r[4 * i + 1], &r[4 * i + 2], &r[4 * i + 3]);
  if (ok) memcpy(chip, r, sizeof r);
#endif
#if defined(__SWITCH__)
  bench_say("DEVICE: Nintendo Switch, %s\n", G.fb_h > 720 ? "docked" : "handheld");
#elif defined(__ANDROID__)
  bench_say("DEVICE: %s %s\n", bench_prop("ro.product.manufacturer"), bench_prop("ro.product.model"));
  bench_say("SYSTEM: Android %s, %d-bit game\n", bench_prop("ro.build.version.release"), (int)sizeof(void *) * 8);
  if (*bench_prop("ro.soc.model")) snprintf(chip, sizeof chip, "%s %s", bench_prop("ro.soc.manufacturer"), bench_prop("ro.soc.model"));
  else snprintf(chip, sizeof chip, "%s", bench_prop("ro.board.platform"));
#elif defined(_WIN32)
  bench_say("SYSTEM: Windows\n");
#elif defined(__APPLE__)
  char model[64] = "";
  size_t n = sizeof model, cn = sizeof chip;
  sysctlbyname("hw.model", model, &n, NULL, 0);
  sysctlbyname("machdep.cpu.brand_string", chip, &cn, NULL, 0);
  bench_say("DEVICE: %s\nSYSTEM: macOS\n", model);
#elif defined(__linux__)
  const char *model = bench_line("/sys/class/dmi/id/product_name", "");
  if (!*model) model = bench_line("/proc/device-tree/model", "");
  if (*model) bench_say("DEVICE: %s\n", model);
  bench_say("SYSTEM: %s\n", *bench_line("/etc/os-release", "PRETTY_NAME=") ? bench_line("/etc/os-release", "PRETTY_NAME=") : "Linux");
#endif
  const char *c = chip + strspn(chip, " ");
  if (*c) bench_say("CHIP: %s\n", c);
  bench_say("GPU: %s\nDRIVER: %s\n", (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION));
}

/* what a run (or the debug build's races) came to: the report in bench_text, and the menu's table */
static int bench_report(void) {
  const time_t now = time(NULL);
  const struct tm tm = *localtime(&now);
  const int free_run = G.menu.win_row; /* (a desktop player's: no vsync, no limit) */
  float *room = malloc(sizeof *room * (size_t)(G_BENCH.n + 1));
  bench_result r[BENCH_SCENES + 1];
  int have = 0;
  if (!room) return 0;
  bench_text[0] = 0;
  bench_say("FURA3DXPLUS BENCHMARK %d\n", BENCH_VERSION);
  bench_say("GAME: Fura3DXPlus %s\nDATE: %04d-%02d-%02d %02d:%02d\n", PORT_VERSION, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
  bench_device();
  bench_say("SCREEN: %d x %d", G.fb_w, G.fb_h);
  if (display_hz > 0.0f) bench_say(", %.0f Hz", (double)display_hz);
  if (G.scene_w > 0) bench_say("\n3D PICTURE: %d x %d", G.scene_w, G.scene_h);
  bench_say("\nFRAME LIMIT: %s\n", free_run ? "none during the benchmark" : "the screen's (the ms show what is left over)");
  if (G.console) bench_say("QUALITY STEPS DOWN: %d%s (DYNAMIC RESOLUTION stands still during the benchmark)\n", G.gov_level, G.gov_fixed ? ", the GPU was lost in an earlier run" : "");
  if (G_BENCH.len && G_BENCH.len != BENCH_STEPS) bench_say("A TEST'S SHORT RUN: %d steps a scene\n", G_BENCH.len);
  for (int k = 0; k <= BENCH_SCENES; ++k) {
    if (!bench_stats(G_BENCH.s, G_BENCH.n, k, free_run, room, &r[k])) continue;
    have |= 1 << k;
    if (k < BENCH_SCENES) bench_say("\n%d. %s: %s\n", k + 1, BENCH_TITLE[k], BENCH_WHAT[k]);
    else bench_say("\nRACES DRIVEN\n");
    if (k < BENCH_SCENES && r[k].steps < G_BENCH.len - 8) bench_say("  THE RACE ENDED EARLY, after %d of %d steps\n", r[k].steps, G_BENCH.len);
    bench_say("  FPS: average %.1f, 1%% low %.1f\n", (double)r[k].fps, (double)r[k].low);
    bench_say("  FRAME: average %.2f ms, p50 %.2f, p95 %.2f, longest %.2f; %d of %d under 57 FPS\n", (double)r[k].dt[0], (double)r[k].dt[1], (double)r[k].dt[2], (double)r[k].dt[3], r[k].slow, r[k].frames);
    bench_say("  CPU: %.2f ms (physics %.2f, p95 %.2f; drawing %.2f, p95 %.2f)\n  PHYSICS: %.2f ms a step, 60 steps a second\n", (double)(r[k].phys[0] + r[k].draw[0]), (double)r[k].phys[0], (double)r[k].phys[1], (double)r[k].draw[0], (double)r[k].draw[1], (double)r[k].step);
    if (r[k].gpu >= 0.0f) bench_say("  WAIT FOR THE GPU: %.2f ms after the CPU is done\n", (double)r[k].gpu);
    bench_say("  SHOWING THE PICTURE: %.2f ms\n  GAME SPEED: %.0f%%\n  HELD BACK BY: %s\n", (double)r[k].swap, 100.0 * (double)r[k].speed, BENCH_BY[r[k].by]);
  }
  free(room);
  bench_say("\nSETTINGS\n");
  const size_t n = strlen(bench_text);
  menu_settings_text(&G.menu, bench_text + n, sizeof bench_text - n);
  G.menu.bench_shown = 0;
  for (int k = 0; k < BENCH_SCENES; ++k) {
    char (*c)[MENU_BENCH_CELL] = G.menu.bench_cell[k];
    memset(c, 0, sizeof G.menu.bench_cell[k]);
    if (!(have & 1 << k)) continue;
    G.menu.bench_shown = 1;
    snprintf(c[0], sizeof c[0], "%s", BENCH_TITLE[k]);
    snprintf(c[1], sizeof c[1], "%.1f", (double)r[k].fps);
    snprintf(c[2], sizeof c[2], "%.1f", (double)r[k].low);
    snprintf(c[3], sizeof c[3], "%.1f MS", (double)(r[k].phys[0] + r[k].draw[0]));
    if (r[k].gpu >= 0.0f) snprintf(c[4], sizeof c[4], "%.1f MS", (double)r[k].gpu);
    else snprintf(c[4], sizeof c[4], "-");
    snprintf(c[5], sizeof c[5], "%.0f%%", 100.0 * (double)r[k].speed);
    snprintf(c[6], sizeof c[6], "%s", BENCH_BY[r[k].by]);
  }
  return have;
}

/* the debug build's files, for tools/compare_switch_perf.py */
void app_bench_flush(void) {
  if (!G_BENCH.debug || G_BENCH.n <= 0) return;
  char path[1200];
  snprintf(path, sizeof path, "%s/bench_%s.csv", G.save_dir, G_BENCH.backend);
  FILE *f = fopen(path, "w");
  if (f) {
    int count[BENCH_SCENES + 1] = { BENCH_WARM, BENCH_WARM, BENCH_WARM }; /* (a scene's first frames are left out already; the tool leaves out the first 120) */
    fprintf(f, "backend,scenario,frame,dt_ms,steps,phys_ms,draw_ms,swap_ms,fb_w,fb_h\n");
    for (int i = 0; i < G_BENCH.n; ++i) {
      const bench_sample *b = &G_BENCH.s[i];
      fprintf(f, "%s,%s,%d,%.3f,%d,%.3f,%.3f,%.3f,%d,%d\n", G_BENCH.backend, BENCH_ID[b->scene], ++count[b->scene], (double)b->dt, b->steps, (double)b->phys, (double)b->draw, (double)b->swap, G.fb_w, G.fb_h);
    }
    fclose(f);
  }
  if (!bench_text[0]) bench_report();
  snprintf(path, sizeof path, "%s/bench_summary.txt", G.save_dir);
  f = fopen(path, "a");
  if (f) fprintf(f, "backend: %s\n%s\n", G_BENCH.backend, bench_text), fclose(f);
  G_BENCH.n = 0;
}

void app_bench_enable(const char *backend, int auto_run, float seconds) {
  if (!G_BENCH.s) G_BENCH.s = malloc(sizeof *G_BENCH.s * BENCH_ROOM);
  if (!G_BENCH.s) return;
  G_BENCH.room = BENCH_ROOM, G_BENCH.debug = 1, G_BENCH.wants = auto_run != 0, G_BENCH.len = (int)(seconds * 60.0f);
  snprintf(G_BENCH.backend, sizeof G_BENCH.backend, "%s", backend && *backend ? backend : "mesa");
  fprintf(stderr, "bench: enabled backend=%s auto=%d\n", G_BENCH.backend, G_BENCH.wants);
}

/* the run is over, or stopped: the player's menus back, as they were */
static void bench_end(int done) {
  const int how = G_BENCH.on;
  bench_leave();
  G_BENCH.on = 0; /* (from here on what is saved is the player's again) */
  G.menu = *G_BENCH.keep;
  free(G_BENCH.keep), G_BENCH.keep = NULL;
  G.camera = G.menu.default_cam % CAM_CYCLE_COUNT, G.fc_ai_diff = -1;
  G.menu.back = G.menu.tap = 0;
  menu_state *m = &G.menu;
  m->bench_msg[0][0] = m->bench_msg[1][0] = 0;
  fprintf(stderr, "bench: %s, %d frames\n", done ? "done" : "stopped", G_BENCH.n);
  if (done && bench_report()) {
    const time_t now = time(NULL);
    const struct tm tm = *localtime(&now);
    char path[1300], name[64];
    snprintf(name, sizeof name, "benchmark-%04d%02d%02d-%02d%02d%02d.txt", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    snprintf(path, sizeof path, "%s/%s", app_exports_folder(), name);
    FILE *f = fopen(path, "w");
    int ok = f && fputs(bench_text, f) >= 0;
    if (f) ok &= fclose(f) == 0;
    if (ok) {
      sd_caps(m->bench_msg[0], sizeof m->bench_msg[0], name);
      snprintf(m->bench_msg[1], sizeof m->bench_msg[1], "%s", sd_copy_out ? "A COPY IS IN DOWNLOADS/FURA3DXPLUS (ANDROID 10 AND UP)." : "IT IS IN THE EXPORTS FOLDER, IN THE SAVE FOLDER.");
      if (sd_copy_out) sd_copy_out(path);
    } else snprintf(m->bench_msg[0], sizeof m->bench_msg[0], "THE RESULT COULD NOT BE WRITTEN TO A FILE");
  } else snprintf(m->bench_msg[0], sizeof m->bench_msg[0], "BENCHMARK STOPPED");
  if (G.console && !G.gov_fixed) G.gov_level = render_hq_level(G_BENCH.keep_level), G.gov_floor = G_BENCH.keep_floor;
  if (how == 2) app_bench_flush(), G_BENCH.quit = 1;
  if (!G_BENCH.debug) free(G_BENCH.s), G_BENCH.s = NULL, G_BENCH.n = G_BENCH.room = 0;
}

static void (*bench_share)(const char *text);
void app_share_hook(void (*share)(const char *text)) { bench_share = share; }

/* before each frame: the row chosen in the menu, a run's next scene, its end */
static void bench_tick(void) {
  static int asked;
  if (!asked) { /* test: MT3DX_BENCH_AUTO=<seconds a scene, 0 the whole> runs it from the start, then quits (as bench.txt does in the Switch's debug build) */
    asked = 1;
    if (getenv("MT3DX_BENCH_AUTO")) app_bench_enable(getenv("MT3DX_BENCH_BACKEND") ? getenv("MT3DX_BENCH_BACKEND") : "linux", 1, (float)atof(getenv("MT3DX_BENCH_AUTO")));
  }
  if (!G_BENCH.on) {
    const int act = G.in_menu && G.menu.screen == MENU_BENCHMARK ? G.menu.bench_act : 0;
    G.menu.bench_act = 0;
    G.menu.bench_share = bench_share != NULL;
    if (G_BENCH.wants) G_BENCH.wants = 0, bench_start(2, (float)G_BENCH.len / 60.0f);
    else if (act == MENU_BENCH_START) bench_start(1, getenv("MT3DX_BENCH_LEN") ? (float)atof(getenv("MT3DX_BENCH_LEN")) : 0.0f); /* (test: MT3DX_BENCH_LEN=<seconds a scene>) */
    else if (act == MENU_BENCH_SEND && bench_share) bench_share(bench_text);
    else if (act == MENU_BENCH_SEND) G.menu.net_act = 4, snprintf(G.menu.bench_msg[0], sizeof G.menu.bench_msg[0], "COPIED"), G.menu.bench_msg[1][0] = 0;
    else if (act == MENU_BENCH_FOLDER) app_exports_folder(), G.menu.net_act = 7;
    return;
  }
  if (!G.in_menu && !G.local_phase && G.movie_len > 0) movie_close(); /* (the episode's opening) */
  int out = G_BENCH.stop || G.paused || G.local_paused || G.hud.pause_pressed;
  G.hud.camera_pressed = G.hud.trans_pressed = 0; /* (the camera and the gearbox stay) */
  for (int p = 0; G.local_phase && p < G.local_n; ++p) {
    out |= G.local_hud[p].pause_pressed != 0;
    G.local_hud[p].camera_pressed = G.local_hud[p].trans_pressed = 0;
  }
  if (out) {
    bench_end(0);
    return;
  }
  const int raced = G.local_phase ? G.local_phase == 5 : !G.in_menu && (G.menu.finish || G.car.race.state != CAR_RACE_RUN);
  if (!raced && G_BENCH.steps < BENCH_WARM + G_BENCH.len) return;
  if (G_BENCH.scene + 1 == BENCH_SCENES) {
    bench_end(1);
    return;
  }
  bench_leave();
  bench_scene(G_BENCH.scene + 1);
}

/* ---- the test version: the list of tests, a card before each with what to look for, the test driven by CPUs, then PASS or FAIL. A
 * test by hand is the usual game from a given page or race on; the line at the bottom held (or both sticks) brings up its question. Everything over the menus and
 * the races (hud_ui), its own input ahead of theirs ---- */
#define TR_COLS 5
static float tr_tile(int i, float *x, float *y) { /* its place on the list; returns its height */
  const float row = fminf(88.0f, 528.0f / (float)((TR.n + TR_COLS - 1) / TR_COLS)); /* (i: its place on the page; more than 30 only with every test shown) */
  *x = 42.0f + 190.0f * (float)(i % TR_COLS), *y = 150.0f + row * (float)(i / TR_COLS);
  return row - 8.0f;
}
static const char *const TR_BUTTON[2][4] = { { "START", "BACK", NULL, NULL }, { "PASS", "FAIL", "AGAIN", "SKIP" } }; /* (AGAIN: GO ON by hand) */
#define TR_BUTTON_Y 640.0f
static int tr_buttons(void) { return TR.at == TR_ASK ? 4 : 2; }
static float tr_button_x(int k) { return 512.0f + 210.0f * ((float)k - 0.5f * (float)(tr_buttons() - 1)) - 97.0f; }
static const char *tr_path(void) {
  static char p[1200];
  snprintf(p, sizeof p, "%s/tests.txt", G.save_dir);
  return p;
}
static void tr_save(void) {
  if (!tr_write(tr_path(), TR.r)) snprintf(TR.msg, sizeof TR.msg, "The results could not be written. Is the memory full?");
}

static void tr_show(int page) { TR.page = (page + TR_PAGES) % TR_PAGES, TR.n = tr_page(TR.page, TR.dev, TR.at_page); }

static void tr_leave(void) { /* out of whatever runs, the menus back as they were */
  if (bench_on()) bench_end(0);
  if (TR.hand) {
    if (!G.local_phase) {
      if (freecam_active()) freecam_leave(0);
      if (!G.in_menu || G.fr_load) freeroam_cleanup();
    }
    vs_off();
    G.menu.pause.open = 0;
  }
  if (G.local_phase || !G.in_menu) bench_leave();
  if (TR.keep) {
    freecam_prefs(TR.keep_fc, 1);
    G.menu = *TR.keep;
    free(TR.keep), TR.keep = NULL;
  }
  G.menu.back = G.menu.tap = 0;
  hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h);
  if (TR.hand == 1) {
    menu_local_play_type_open(&G.menu, 1);
    if (!G.menu.n_own) G.menu.save_pick = 1, G.menu.save_pick_new = 0; /* (answered before START had loaded the save) */
  }
}

static void tr_open_scene(void) {
  TR.held = TR.cam_on = 0, TR.since = (float)TR.sum;
  if (G.local_phase || !G.in_menu) bench_leave();
  G.menu = *TR.keep;
  menu_test_rules(&G.menu);
  const char *say = tr_scene(TR_TESTS[TR.sel].run, TR.scene);
  fprintf(stderr, "test: %s, scene %d: %.*s\n", TR_TESTS[TR.sel].id, TR.scene + 1, (int)strcspn(say, "|"), say);
  if (tr_number(say, "BENCH", 0)) {
    bench_start(1, 0.0f);
    return;
  }
  G.menu.rscale = tr_number(say, "SCALE", G.menu.rscale);
  G.menu.dyn_res = tr_number(say, "DYN", G.menu.dyn_res);
  G.menu.local_tabletop = tr_number(say, "LOCAL_TABLETOP", 0) != 0;
  int fc[8] = { 0 };
  freecam_prefs(fc, 0);
  fc[5] = tr_number(say, "FOCUS", 0), fc[6] = tr_number(say, "HUD", 0);
  freecam_prefs(fc, 1);
  local_test_open(tr_value(say, "LOCAL_TEST"));
}

static void tr_start(void) {
  const char *say = TR_TESTS[TR.sel].run;
  TR.hand = TR_TESTS[TR.sel].todo ? *say ? 1 : 2 : 0;
  TR.msg[0] = 0, TR.button = 0, TR.hold = -1.0f, TR.sticks = 0, TR.finger = NULL;
  if (TR.hand == 2) {
    TR.at = TR_ASK;
    return;
  }
  if (TR.hand) {
    TR.r[TR.sel].state = TR_BYHAND, TR.r[TR.sel].note[0] = 0;
    tr_save();
    TR.scene = 0, TR.at = TR_HAND;
    fprintf(stderr, "test: %s, by hand: %s\n", TR_TESTS[TR.sel].id, say);
    menu_test_open(&G.menu, tr_value(say, "GO") ? tr_value(say, "GO") : "npc");
    if (tr_value(say, "LOCAL_TEST")) local_test_open(tr_value(say, "LOCAL_TEST"));
    return;
  }
  if (!TR.keep) {
    TR.keep = malloc(sizeof *TR.keep);
    if (!TR.keep) { snprintf(TR.msg, sizeof TR.msg, "Not enough memory"); return; }
    *TR.keep = G.menu;
    freecam_prefs(TR.keep_fc, 0);
  }
  tr_result *r = &TR.r[TR.sel];
  r->state = TR_RUNNING, r->note[0] = 0;
  tr_save(); /* (before it: should the game not come back from it) */
  TR.frames = TR.stop = TR.scene = 0, TR.sum = 0.0, TR.worst = 0.0f, TR.ema = 1.0f / 60.0f;
  TR.in_frames = 0, TR.in_sum = TR.in_worst = 0.0f;
  TR.msg[0] = 0;
  TR.at = TR_RUN;
  tr_open_scene();
}

static void tr_ask(void) {
  if (TR.hand) { /* (the game stays as it is under the question, a race paused: GO ON) */
    if (TR.finger) { /* (the finger is off whatever is under the line: it presses nothing when it lets go) */
      void *id = TR.finger;
      app_touch(id, TOUCH_MOVED, -4000, -4000);
      app_touch(id, TOUCH_ENDED, -4000, -4000);
    }
    if (G.local_phase == 4 && !G.local_paused && !freecam_active()) local_pause_open(0);
    else if (app_racing()) G.hud.pause_pressed++;
    TR.at = TR_ASK, TR.button = 0;
    return;
  }
  tr_leave();
  TR.at = TR_ASK, TR.button = 0;
  int at = 0;
  if (TR.frames > 30) at = snprintf(TR.msg, sizeof TR.msg, "%.1f FPS on average, longest frame %.0f ms", (double)TR.frames / TR.sum, (double)(1000.0f * TR.worst));
  if (TR.in_frames > 30) snprintf(TR.msg + at, sizeof TR.msg - (size_t)at, "%scars coming in: %.1f FPS, longest frame %.0f ms", at ? "; " : "", (double)((float)TR.in_frames / TR.in_sum), (double)(1000.0f * TR.in_worst));
}

static void tr_answer(int state) {
  if (TR.hand == 1) tr_leave();
  TR.hand = 0;
  const time_t now = time(NULL);
  const struct tm tm = *localtime(&now);
  tr_result *r = &TR.r[TR.sel];
  r->state = state;
  snprintf(r->note, sizeof r->note, "%04d-%02d-%02d %02d:%02d%s%s", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, TR.msg[0] ? ", " : "", TR.msg);
  TR.msg[0] = 0;
  tr_save();
  int at = 0, next = 0; /* (the next open one of the page; none: the list) */
  while (at < TR.n - 1 && TR.at_page[at] != TR.sel) at++;
  do next = (next + 1) % TR.n; while (next && TR.r[TR.at_page[(at + next) % TR.n]].state != TR_OPEN);
  TR.sel = TR.at_page[(at + next) % TR.n], TR.button = 0, TR.at = next ? TR_CARD : TR_LIST;
}

/* the results as one text, to a file and out as the benchmark's go */
static void tr_send(void) {
  const time_t now = time(NULL);
  const struct tm tm = *localtime(&now);
  char path[1300], name[64];
  bench_text[0] = 0;
  bench_say("FURA3DXPLUS TESTS\nGAME: Fura3DXPlus %s\nDATE: %04d-%02d-%02d %02d:%02d\n", PORT_VERSION, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
  bench_device();
  bench_say("SCREEN: %d x %d\n\n", G.fb_w, G.fb_h);
  for (int i = 0; i < TR_N; ++i)
    if (TR.r[i].state) bench_say("%s %s %s%s%s%s\n", TR_TESTS[i].id, TR_WORD[TR.r[i].state], TR.r[i].note, TR_TESTS[i].covers ? " [" : "", TR_TESTS[i].covers ? TR_TESTS[i].covers : "", TR_TESTS[i].covers ? "]" : "");
  snprintf(name, sizeof name, "tests-%04d%02d%02d-%02d%02d%02d.txt", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
  snprintf(path, sizeof path, "%s/%s", app_exports_folder(), name);
  FILE *f = fopen(path, "w");
  int ok = f && fputs(bench_text, f) >= 0;
  if (f) ok &= fclose(f) == 0;
  snprintf(TR.msg, sizeof TR.msg, ok ? "Saved: exports/%s in the save folder" : "The file could not be written: %s", name);
  if (ok && sd_copy_out) sd_copy_out(path);
  if (bench_share) bench_share(bench_text);
}

static void tr_press(int k) { /* a button of the card or the question */
  if (TR.at == TR_CARD) {
    if (k) TR.at = TR_LIST;
    else tr_start();
  } else if (k == 2 && TR.hand == 1) TR.at = TR_HAND, TR.hold = -1.0f, TR.sticks = 0, TR.finger = NULL;
  else if (k == 2 && TR.hand) TR.at = TR_LIST, TR.hand = 0;
  else if (k == 2) tr_start();
  else tr_answer(k == 0 ? TR_PASS : k == 1 ? TR_FAIL : TR_SKIP);
}

static int tr_act(int act) {
  if (!TR.at || TR.at == TR_HAND) return 0;
  if (TR.at == TR_RUN) {
    if (act == MENU_ACT_BACK) TR.stop = 1;
    return 1;
  }
  const int d = act == BM_LEFT ? -1 : act == BM_RIGHT ? 1 : act == BM_UP ? -TR_COLS : act == BM_DOWN ? TR_COLS : 0;
  if (TR.at == TR_LIST) { /* (after the tests: SEND; left and right past an end: the next page) */
    int at = 0;
    while (at < TR.n && TR.at_page[at] != TR.sel) at++;
    if (act == BM_LEFT && (at == 0 || at == TR.n)) tr_show(TR.page - 1), at = at ? TR.n : TR.n - 1;
    else if (act == BM_RIGHT && at >= TR.n - 1) tr_show(TR.page + 1), at = at == TR.n ? TR.n : 0;
    else if (d && at == TR.n) at = d < 0 && TR.n ? TR.n - 1 : TR.n;
    else if (d) at = at + d < 0 ? at : at + d > TR.n ? TR.n : at + d;
    else if (act == BM_OK && TR.sel == TR_N) tr_send();
    else if (act == BM_OK) TR.at = TR_CARD, TR.button = 0, TR.msg[0] = 0;
    TR.sel = at >= 0 && at < TR.n ? TR.at_page[at] : TR_N;
    return 1;
  }
  const int n = tr_buttons();
  if (d) TR.button = (TR.button + (d < 0 ? n - 1 : 1)) % n;
  else if (act == BM_OK) tr_press(TR.button);
  else if (act == BM_BACK && TR.at == TR_CARD) TR.at = TR_LIST;
  return 1;
}

static int tr_input(int kind, int code, int down) {
  if (!TR.at) return 0;
  if (TR.at == TR_HAND) {
    const unsigned bit = kind != BIND_PAD ? 0 : code == BP_LSTICK ? 1 : code == BP_RSTICK ? 2 : 0;
    TR.sticks = down ? TR.sticks | bit : TR.sticks & ~bit;
    return 0;
  }
  const int act = bind_lookup(BIND_MENU, kind, code), race = bind_lookup(BIND_RACE, kind, code);
  if (!down) return 0; /* (a key let go: whoever saw it pressed) */
  if (TR.at == TR_RUN && ((race >= 0 && RACE_KEY[race] == APP_KEY_PAUSE) || (kind == BIND_PAD && code == BP_START))) TR.stop = 1;
  else if (act >= 0) tr_act(act);
  return 1;
}

#define TR_LINE_Y 738.0f
static int tr_line_on(void) { return !app_racing() && !freecam_input(); } /* (the line can be held: not while the finger drives or flies) */
static int tr_touch(void *id, int phase, float x, float y) {
  if (!TR.at) return 0;
  if (TR.at == TR_HAND) {
    const int on = y > TR_LINE_Y && fabsf(x - 512.0f) < 260.0f && tr_line_on();
    if (phase == TOUCH_BEGAN && on) TR.finger = id;
    else if (id == TR.finger && (phase == TOUCH_ENDED || !on)) TR.finger = NULL;
    return 0;
  }
  if (phase != TOUCH_BEGAN) return 1;
  if (TR.at == TR_RUN) {
    TR.stop = 1;
    return 1;
  }
  if (TR.at == TR_LIST) {
    float tx0, ty0;
    if (y > 90 && y < 142 && x > 42 && x < 982) {
      tr_show((int)((x - 42.0f) * TR_PAGES / 940.0f));
      TR.sel = TR.n ? TR.at_page[0] : TR_N;
      return 1;
    }
    for (int i = 0; i < TR.n; ++i) {
      const float h = tr_tile(i, &tx0, &ty0);
      if (x < tx0 || x > tx0 + 180 || y < ty0 || y > ty0 + h) continue;
      TR.sel = TR.at_page[i];
      tr_act(BM_OK);
      return 1;
    }
    if (y > 680 && x > 332 && x < 692) TR.sel = TR_N, tr_act(BM_OK);
    return 1;
  }
  for (int k = 0; k < tr_buttons(); ++k)
    if (y > TR_BUTTON_Y - 4 && y < TR_BUTTON_Y + 76 && x > tr_button_x(k) && x < tr_button_x(k) + 194) { TR.button = k, tr_press(k); break; }
  return 1;
}

/* before each frame: the list opens once the game is up, and a scene goes on to the next at its end */
static void tr_tick(float dt) {
  static int asked;
  if (!asked) {
    if (!getenv("MT3DX_TESTS")) { asked = 1; return; }
    if (!G.in_menu || menu_booting(&G.menu)) return;
    asked = 1;
#ifdef __SWITCH__
    TR.dev = 'S';
#elif defined(__ANDROID__)
    TR.dev = 'A';
#else
    TR.dev = 'L';
#endif
    if (strstr(getenv("MT3DX_TESTS"), "all")) TR.dev = 0;
    tr_read(tr_path(), TR.r);
    for (int i = 0; i < TR_N; ++i) { /* (the game was closed in a test by hand: on with it, from the title as at any start) */
      if (TR.r[i].state != TR_BYHAND || !TR_TESTS[i].todo) continue;
      tr_show(TR_TESTS[i].page);
      TR.sel = i, TR.hand = 1, TR.at = TR_HAND, TR.hold = -1.0f;
      snprintf(TR.msg, sizeof TR.msg, "The game was started again during this test. If it had closed by itself, that is a FAIL.");
      return;
    }
    menu_local_play_type_open(&G.menu, 1); /* (a page that stays: no attract movies under the list) */
    if (!G.menu.n_own) G.menu.save_pick = 1, G.menu.save_pick_new = 0; /* (the save, as START loads it) */
    TR.at = TR_LIST, TR.sel = TR_N;
    for (int p = 0; p < TR_PAGES && TR.sel == TR_N; ++p) {
      tr_show(p);
      for (int i = TR.n - 1; i >= 0; --i)
        if (TR.r[TR.at_page[i]].state == TR_OPEN) TR.sel = TR.at_page[i];
    }
  }
  static int wait;
  if (TR.at && TR.at != TR_RUN && strstr(getenv("MT3DX_TESTS"), "auto") && ++wait > (TR.at == TR_HAND ? 200 : 60)) { /* nobody there: every open test runs once and stays without an answer */
    wait = 0;
    static int pages;
    if (TR.at == TR_ASK) tr_answer(TR_SKIP);
    else if (TR.at == TR_HAND) tr_ask();
    else if (TR.sel < TR_N && TR.r[TR.sel].state == TR_OPEN) tr_act(BM_OK);
    else if (++pages < 2 * TR_PAGES) { /* (the next page with an open one) */
      tr_show(TR.page + 1), TR.sel = TR_N;
      for (int i = TR.n - 1; i >= 0; --i)
        if (TR.r[TR.at_page[i]].state == TR_OPEN) TR.sel = TR.at_page[i];
    } else wait = -1 << 30, fprintf(stderr, "test: all done\n"), tr_send();
  }
  if (TR.at == TR_HAND) {
    TR.hold = TR.sticks == 3 || (TR.finger && tr_line_on()) ? fmaxf(TR.hold, 0.0f) + dt : -1.0f;
    if (TR.hold > 0.8f) tr_ask();
  }
  if (TR.at != TR_RUN) return;
  const char *say = tr_scene(TR_TESTS[TR.sel].run, TR.scene);
  int over = 0;
  if (tr_number(say, "BENCH", 0)) {
    if (bench_on() && !TR.stop) return;
    snprintf(TR.msg, sizeof TR.msg, "%s", TR.stop ? "stopped" : "its report is in the exports folder");
    over = 1;
  } else {
    const int racing = G.local_phase == 4;
    TR.held++;
    if (G.local_phase == 6 && menu_vs_match_moves(&G.local_load) && G.local_load.vs.match_t > 1) TR.in_sum += dt, TR.in_frames++, TR.in_worst = fmaxf(TR.in_worst, dt);
    if (racing) {
      if (G.race_frames > 60) TR.sum += dt, TR.frames++, TR.worst = fmaxf(TR.worst, dt), TR.ema += (dt - TR.ema) * 0.05f;
      if (tr_value(say, "CAM") && G.race_frames >= 120 && !freecam_active() && freecam_local_ok()) freecam_local_enter();
      if (!TR.cam_on && G.race_frames >= 120 && freecam_active() && (tr_value(say, "CAM") || tr_value(say, "NEXTCAM"))) TR.cam_on = 1, freecam_test(tr_number(say, "CAM", 0), 1, 0, tr_number(say, "AUTO", 0));
      const int car = 60 * tr_number(say, "NEXTCAR", 0), cam = 60 * tr_number(say, "NEXTCAM", 0);
      const int step = (int)(TR.sum * 60.0), was = (int)((TR.sum - (double)dt) * 60.0);
      if (car && step / car != was / car) freecam_next_car();
      if (cam && step / cam != was / cam) freecam_test(step / cam % 14, 1, 0, 0);
    }
    over = tr_number(say, "INTRO", 0) ? racing && G.race_frames > 90 : tr_number(say, "FINISH", 0) ? G.local_phase == 5 : racing && G.race_frames > 60 && (float)TR.sum - TR.since + 1.0f >= (float)tr_number(say, "SECS", 20);
    over |= G.local_phase == 5 || (G.local_phase == 0 && TR.held > 5); /* (the race is over before that, or could not start) */
    G.local_paused = 0;
  }
  if (!over && !TR.stop) return;
  if (!TR.stop && tr_scene(TR_TESTS[TR.sel].run, TR.scene + 1)) {
    TR.scene++;
    tr_open_scene();
    return;
  }
  tr_ask();
}

/* words in lines of at most w points; returns the y after the last. No rgb (TR_MEASURE): only measured */
#define TR_MEASURE 0xFFFFFFFFu
static float tr_para(const char *s, float x, float y, float size, float w, unsigned rgb) {
  while (*s) {
    char line[160];
    int n = 0, cut = 0;
    while (s[n] && n < (int)sizeof line - 1) {
      line[n] = s[n], line[n + 1] = 0;
      if (hud_ui_label_width(line, size) > w) break;
      n++;
      if (!s[n] || s[n] == ' ') cut = n;
    }
    if (!cut) cut = n ? n : 1;
    snprintf(line, sizeof line, "%.*s", cut, s);
    if (rgb != TR_MEASURE) hud_ui_label(line, x, y, size, rgb, 1);
    y += 1.35f * size;
    s += cut;
    while (*s == ' ') s++;
  }
  return y;
}

static void tr_draw(void) {
  if (!TR.at) return;
  static const unsigned COLOR[TR_STATES] = { 0x26282E, 0x1B6E33, 0xA81E24, 0x5E646C, 0xA85A00, 0xA85A00, 0xA85A00 };
  char t[160];
  const float edge = G.edge;
  int done = 0;
  int all = 0;
  for (int i = 0; i < TR_N; ++i) {
    if (TR.dev && !strchr(TR_TESTS[i].on, TR.dev)) continue;
    all++, done += TR.r[i].state != TR_OPEN && TR.r[i].state < TR_RUNNING;
  }
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, G.fb_w, G.fb_h);
  hud_ui_begin(G.hud.screen_w, G.hud.screen_h);
  const tr_test *test = &TR_TESTS[TR.sel < TR_N ? TR.sel : 0];
  if (TR.at == TR_HAND) {
    snprintf(t, sizeof t, "TEST %s   %s", test->id, TR.hold >= 0.0f ? "HOLD ..." : tr_line_on() ? "DONE? HOLD HERE, OR L3 + R3" : "DONE? PAUSE FIRST, OR HOLD L3 + R3");
    const float w = hud_ui_text_width(t, 1.8f);
    hud_ui_rrect(512.0f - 0.5f * w - 10, 744, w + 20, 21, 4, 0.04f, 0.04f, 0.05f, 0.75f);
    hud_ui_text(t, 512.0f - 0.5f * w, 748, 1.8f, 1.0f, 0.55f, 0.15f, 1);
    hud_ui_end();
    return;
  }
  if (TR.at == TR_RUN) { /* one line, out of the HUD's way */
    if (!bench_on()) {
      snprintf(t, sizeof t, "TEST %s   %d / %d   %.0f FPS   TAP OR PAUSE: ANSWER NOW", test->id, done + 1, all, TR.ema > 1e-4f ? (double)(1.0f / TR.ema) : 0.0);
      const float w = hud_ui_text_width(t, 1.8f);
      hud_ui_rrect(512.0f - 0.5f * w - 10, 744, w + 20, 21, 4, 0.04f, 0.04f, 0.05f, 0.8f);
      hud_ui_text(t, 512.0f - 0.5f * w, 748, 1.8f, 1.0f, 0.55f, 0.15f, 1);
    }
    hud_ui_end();
    return;
  }
  hud_ui_rect(-edge, 0, 1024.0f + 2.0f * edge, 768, 0.05f, 0.05f, 0.06f, 1);
  hud_ui_rect(-edge, 0, 1024.0f + 2.0f * edge, 86, 0.04f, 0.04f, 0.05f, 1);
  hud_ui_rect(-edge, 84, 1024.0f + 2.0f * edge, 3, 1.0f, 0.42f, 0.05f, 1);
  hud_ui_text(TR.at == TR_LIST ? "TESTS" : TR.at == TR_CARD ? "NEXT TEST" : "HOW WAS IT?", 42, 26, 5.0f, 1, 1, 1, 1);
  snprintf(t, sizeof t, "%d OF %d DONE", done, all);
  hud_ui_text(t, 982.0f - hud_ui_text_width(t, 3.0f), 34, 3.0f, 1.0f, 0.55f, 0.15f, 1);
#define TR_RGB(c) (float)((c) >> 16) / 255.0f, (float)((c) >> 8 & 255) / 255.0f, (float)((c) & 255) / 255.0f
  if (TR.at == TR_LIST) {
    for (int p = 0; p < TR_PAGES; ++p) { /* the pages, each with how many are open */
      const float w = 940.0f / TR_PAGES, x = 42.0f + w * (float)p;
      int at[TR_N], open = 0;
      const int n = tr_page(p, TR.dev, at);
      for (int i = 0; i < n; ++i) open += TR.r[at[i]].state == TR_OPEN;
      snprintf(t, sizeof t, "%s  %d", TR_PAGE[p], open);
      hud_ui_button(x + 2, 96, w - 4, 40, p == TR.page);
      const float size = fminf(1.9f, (w - 16.0f) / fmaxf(hud_ui_text_width(t, 1.0f), 1.0f));
      hud_ui_text(t, x + 0.5f * (w - hud_ui_text_width(t, size)), 116.0f - 3.5f * size, size, 1, 1, 1, open ? 1.0f : 0.5f);
    }
    for (int at = 0; at < TR.n; ++at) {
      float x, y;
      const int i = TR.at_page[at];
      const float h = tr_tile(at, &x, &y);
      const unsigned c = COLOR[TR.r[i].state];
      hud_ui_rrect(x, y, 180, h, 6, TR_RGB(c), 1);
      if (i == TR.sel) hud_ui_srrect(x - 3, y - 3, 186, h + 6, 8, 4, 1.0f, 0.55f, 0.15f, 1);
      hud_ui_text(TR_TESTS[i].id, x + 12, y + 14, 3.4f, 1, 1, 1, 1);
      hud_ui_text(TR_WORD[TR.r[i].state], x + 168.0f - hud_ui_text_width(TR_WORD[TR.r[i].state], 1.8f), y + 20, 1.8f, 1, 1, 1, 0.9f);
      float size = 17;
      const float w = hud_ui_label_width(TR_TESTS[i].title, size);
      if (w > 160) size *= 160 / w;
      hud_ui_label(TR_TESTS[i].title, x + 12, y + 58, size, 0xFFFFFF, 0.85f);
    }
    hud_ui_button(332, 684, 360, 52, TR.sel == TR_N);
    hud_ui_text("SEND THE RESULTS", 512.0f - 0.5f * hud_ui_text_width("SEND THE RESULTS", 2.8f), 700, 2.8f, 1, 1, 1, 1);
    hud_ui_label(TR.msg, 512.0f - 0.5f * hud_ui_label_width(TR.msg, 18), 752, 18, 0xFFB060, 1);
  } else {
    const float px = -fminf(edge, 60.0f) + 100.0f, w = 1024.0f - 2.0f * px;
    snprintf(t, sizeof t, "%s   %s", test->id, test->title);
    hud_ui_label(t, px, 128, 36, 0xFFFFFF, 1);
    float size = 28, y; /* (as large as it fits over the buttons) */
    do {
      size -= 1.0f, y = 172.0f;
      if (test->todo) y = tr_para(test->todo, px, y + 34, size, w, TR_MEASURE) + 12;
      y = tr_para(test->look, px, y + 34, size, w, TR_MEASURE) + 12;
      if (TR.msg[0]) y = tr_para(TR.msg, px, y, 20, w, TR_MEASURE);
    } while (y > TR_BUTTON_Y - 22 && size > 14.0f);
    y = 172.0f;
    if (test->todo) {
      hud_ui_label("Do this:", px, y, 22, 0xFF8C26, 1);
      y = tr_para(test->todo, px, y + 34, size, w, 0xE8EAEE) + 12;
    }
    hud_ui_label(TR.at == TR_CARD ? "Look for this:" : "It should have been like this:", px, y, 22, 0xFF8C26, 1);
    y = tr_para(test->look, px, y + 34, size, w, 0xE8EAEE) + 12;
    if (TR.msg[0]) tr_para(TR.msg, px, y, 20, w, 0xB9C0CC);
    for (int k = 0; k < tr_buttons(); ++k) {
      const char *w = TR.at == TR_ASK && TR.hand && k == 2 ? (TR.hand == 1 ? "GO ON" : "BACK") : TR.at == TR_CARD && !k && test->todo && !*test->run ? "ANSWER" : TR_BUTTON[TR.at == TR_ASK][k];
      hud_ui_button(tr_button_x(k), TR_BUTTON_Y, 194, 68, k == TR.button);
      hud_ui_text(w, tr_button_x(k) + 97.0f - 0.5f * hud_ui_text_width(w, 3.6f), TR_BUTTON_Y + 21, 3.6f, 1, 1, 1, 1);
    }
  }
  hud_ui_end();
#undef TR_RGB
}
#endif

static void app_frame_body(float dt) {
  net_log_force(G.menu.net_log);
  hud_set_ping(G.menu.net_ping);
  if (G.menu.screen == MENU_NETWORK && G.in_menu && !(G.menu.t % 30)) net_info_fill(&G.menu, 0); /* (the network options' lines, twice a second) */
  double frame_start = now_ms();
  gov_for(G.local_phase == 4 || G.local_phase == 5 ? local_views() : 0);
  G.menu.sharp_on = G.menu.ao_on = G.menu.bloom_on = G.menu.ssao_on = 0; /* (the FSR sharpening, the baked ambient occlusion, the bloom and the SSAO are not offered: off, whatever an old options file says) */
  { /* the textures' sharpness (HUD OPTIONS; save_dir/graphics's lodbias or WMMT_LODBIAS keep their say on a test) */
    static int forced = -1;
    if (forced < 0) forced = getenv("WMMT_LODBIAS") != NULL;
    if (G.console && !forced) render_lod_bias(menu_mip_bias(&G.menu));
  }
  { /* ANISOTROPIC FILTERING: the textures loaded from now on (those up already keep theirs till the next start); WMMT_ANISO keeps its say */
    static int applied = -1;
    const int a = G.menu.aniso >= 0 && G.menu.aniso <= 4 ? G.menu.aniso : 4;
    if (G.console && !getenv("WMMT_ANISO") && a != applied) {
      render_aniso((float)MENU_ANISO[a]);
      if (applied >= 0) fprintf(stderr, "graphics: anisotropic filtering %dx\n", MENU_ANISO[a]);
      applied = a;
    }
  }
  app_volume_now();
  G.frame_start = frame_start;
  render_look_poll();
  anm_trim();
  if (dt > 0.1f) dt = 0.1f;
  if (getenv("MT3DX_FAKE_DT")) dt = (float)atof(getenv("MT3DX_FAKE_DT")); /* test: the time of a faster display's frames (1/120: the game must run at its speed, not twice it) */
  if (dt > 0) disp_dt += (dt - disp_dt) * 0.05f;
  { /* the frames over the last half second (an average of 1 / dt reads high when the frames' lengths differ, as a 120 Hz panel's under the 60 FPS LOCK do: 62 for a true 60) */
    static float span;
    static int count;
    span += dt, ++count;
    if (span >= 0.5f) G.fps = (float)count / span, span = 0, count = 0;
    else if (G.fps <= 0) G.fps = 1.0f / (dt > 0 ? dt : 1.0f / 60.0f);
  }
  wpk_ao(G.ao_test >= 0 ? G.ao_test : G.menu.ao_on);
#ifdef WMMT_EGL
  /* test: the versus stars screen for "stars change [wins]" once the car or game mode select is up */
  static int star_test;
  if (getenv("WMMT_STAR") && !star_test && G.in_menu && (G.menu.screen == MENU_MAKER || G.menu.screen == MENU_GAME)) {
    star_test = 1;
    int from = 0, d = 0, w = 0;
    sscanf(getenv("WMMT_STAR"), "%d %d %d", &from, &d, &w);
    G.menu.star_from = from, G.menu.star_delta = d;
    G.menu.vs_stars_car[G.menu.maker][menu_slot(&G.menu)] = from + d;
    G.menu.vs_wins_car[G.menu.maker][menu_slot(&G.menu)] = w;
    menu_vs_star_open(&G.menu);
  }
  /* test: the ghost battle's crown screen */
  if (getenv("MT3DX_GHOST_CROWN") && !star_test && G.in_menu && (G.menu.screen == MENU_MAKER || G.menu.screen == MENU_GAME)) {
    star_test = 1;
    menu_ghost_crown_test(&G.menu, atoi(getenv("MT3DX_GHOST_CROWN")));
  }
  /* test: the ghost battle's crown-taken screen */
  if (getenv("MT3DX_GHOST_TAKEN") && !star_test && G.in_menu && (G.menu.screen == MENU_MAKER || G.menu.screen == MENU_GAME)) {
    star_test = 1;
    menu_ghost_taken_test(&G.menu);
  }
  /* test: the ghost battle's coin screen for "coins won, then held" */
  if (getenv("MT3DX_GHOST_COINS") && !star_test && G.in_menu && (G.menu.screen == MENU_MAKER || G.menu.screen == MENU_GAME)) {
    int won = 1, total = 1;
    star_test = 1;
    sscanf(getenv("MT3DX_GHOST_COINS"), "%d %d", &won, &total);
    menu_ghost_coins_open(&G.menu, won, total);
  }
#endif
  local_test_check();
  if (G.local_phase != 0) {
    local_mp_frame(dt, frame_start);
    return;
  }
  if (G.in_menu) {
    G.interp = 0; /* (the menus run on the arcade's 60 Hz as they are) */
    menu_frame(dt, frame_start);
    perf_menu(dt, now_ms() - frame_start);
    return;
  }

  /* a versus: the server hears from this app all through the race (and its end) */
  if (G.vs_race && net_is_open()) {
    char name[NET_NAME + 1];
    unsigned char profile[VS_PROFILE_SENT]; /* (was VS_PROFILE: three bytes short of what vs_profile writes) */
    vs_name(name, sizeof name);
    vs_profile(profile);
    /* (a host relays the others' packets all through it too) */
    if (vs_host_is_open()) vs_host_poll(now_ms() * 1e-3, name);
    /* (LOADED still for the race's first seconds: a machine slower to load sees it, not only 1) */
    net_poll(now_ms() * 1e-3, G.race_frames < 180 ? MENU_VS_LOADED : 1, name, profile, sizeof profile);
    if (getenv("MT3DX_VSLEAVE") && G.race_frames > (int)(atof(getenv("MT3DX_VSLEAVE")) * 60.0)) { /* test: leave the race after n s: closing the game (BYE), or with
                                                                                                    * MT3DX_VSLEAVE_SILENT=1 vanishing (no BYE, as a lost connection) */
      fprintf(stderr, "MT3DX_VSLEAVE: leaving the race%s\n", getenv("MT3DX_VSLEAVE_SILENT") ? " silently" : "");
      fflush(stderr);
      if (!getenv("MT3DX_VSLEAVE_SILENT")) net_close();
      _exit(0);
    }
    vs_left_check();
    if (G.vs_left_t && ++G.vs_left_t > 180) G.vs_left_t = 0;
    /* the host closed its game (or went quiet once the race is on: its app gone): the notice,
     * then back to the versus screen (the other one drove on alone) */
    if (!G.vs_closed && !G.menu.finish &&
        (net_host_closed() ||
         (G.car.race.state == CAR_RACE_RUN && G.car.race.countdown <= 0.0f && net_silence(now_ms() * 1e-3) > VS_GONE_RACE))) {
      G.vs_closed = 1;
      for (int i = 0; i < G.n_rival; ++i) car_link_drop(G.rival_pcb[i]); /* prevent junction deadlock during the 3s closed notice */
      fprintf(stderr, "versus: the host %s\n", net_host_closed() ? "closed the game" : "went quiet");
    }
  }
  /* PRACTICE: the lobby kept, and back to it when it is time (everyone else ready, the host's START, the game gone) */
  vs_practice_poll();
  if (G.practice_pull) {
    const char *why = G.practice_pull;
    G.practice_pull = NULL;
    const int gone = !net_is_open() || net_host_closed() || (!vs_host_is_open() && net_silence(now_ms() * 1e-3) > VS_GONE);
    fprintf(stderr, "versus: PRACTICE's race left: %s\n", why);
    G.paused = 0;
    snd_quiet();
    hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h);
    if (gone) {
      vs_off();
      G.menu.vs.state = MENU_VS_OFF, G.menu.vs.n = 0;
    }
    menu_vs_practice_end(&G.menu, why);
    G.in_menu = 1;
    if (G.perf) fflush(G.perf);
    menu_frame(0, frame_start);
    return;
  }
  /* the hang check: a race whose clock has not moved for VS_HANG seconds (it waits for a machine that is not coming), or that has heard nothing from the host
   * for as long, sends everyone back to the menu to try again (each machine on its own; the host's leaving closes the game for the rest) */
  if (G.vs_race && !G.vs_closed && !G.menu.finish && !G.paused) {
    double t = now_ms() * 1e-3;
    if (G.vs_prog_t == 0 || G.car.lamp_tick != G.vs_prog_tick) G.vs_prog_tick = G.car.lamp_tick, G.vs_prog_t = t;
    if (t - G.vs_prog_t > VS_HANG || (net_is_open() && net_silence(t) > VS_HANG)) {
      fprintf(stderr, "versus: the race stood still for %.0f s (heard from the host %.0f s ago), back to the lobby\n", t - G.vs_prog_t, net_silence(t));
      G.vs_closed_msg = "THE RACE TIMED OUT. PLEASE TRY AGAIN.";
      G.vs_closed = 1;
    }
  }
  if (G.vs_closed && ++G.vs_closed > VS_CLOSED_NOTICE) {
    vs_off();
    G.vs_closed = 0;
    G.paused = 0;
    snd_quiet();
    hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h);
    menu_vs_closed(&G.menu, G.vs_closed_msg ? G.vs_closed_msg : "THE HOST CLOSED THE GAME");
    G.vs_closed_msg = NULL;
    G.vs_prog_t = 0;
    car_lab_reset();
    G.in_menu = 1;
    if (G.perf) fflush(G.perf);
    menu_frame(0, frame_start);
    return;
  }
  /* the story ending (menu.c): its frames over the movie, the movie held at its end; a tap to
   * the logo; then the menus */
  int ending = G.menu.ending == 2;
  if (ending) {
    int steps = arcade_steps(dt);
    if (steps < 1 && !fast_display) steps = 1;
    if (G.menu.ending_skip == 1 && G.menu.ending_t < MENU_ENDING_SKIP) {
      fprintf(stderr, "story ending: skipped at frame %d\n", G.menu.ending_t);
      G.menu.ending_t = MENU_ENDING_SKIP;
      G.menu.ending_skip = 2;
    }
    G.menu.ending_t += steps;
    if (G.menu.ending_t >= MENU_ENDING_LEN) {
      fprintf(stderr, "story ending: over\n");
      if (G.movie_len > 0) car_movie_end(), hud_demo_end();
      G.movie_len = 0;
      snd_quiet();
      hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h);
      G.story_race = 0;
      car_carry_gear(0);
      menu_ending_done(&G.menu);
      car_lab_reset();
      G.in_menu = 1;
      if (G.perf) fflush(G.perf);
      menu_frame(0, frame_start);
      return;
    }
  }
  int movie = G.movie_len > 0 || ending;
  /* the pause menu: the race stands still under it (not once the race has stopped running) */
  { /* test: MT3DX_VSPAUSE=<n> presses the pause at a versus race's frame n and leaves it after 10 s (the pilot drives the car meanwhile) */
    static int pf = -2, held;
    if (pf == -2) pf = getenv("MT3DX_VSPAUSE") ? atoi(getenv("MT3DX_VSPAUSE")) : 0;
    if (pf > 0 && G.vs_race && !movie) {
      if (!G.paused && G.race_frames == pf) G.hud.pause_pressed = 1;
      if (G.paused && ++held == (getenv("MT3DX_VSPAUSE_FOR") ? atoi(getenv("MT3DX_VSPAUSE_FOR")) : 600)) G.paused = 0, G.hud.pause_pressed = 0; /* (MT3DX_VSPAUSE_FOR: held that many frames) */
    }
  }
  { /* test: MT3DX_PAUSEAT=<n>[:<choice>] presses the pause at a race's frame n; the choice (0 continue, 1 restart, 2 exit) is decided 3 s later
     * (none: it stays up; 10 + k: k chosen after 1 s and left up). The restart starts the race over once: a second pause is not pressed */
    static int pf = -2, choice = -1, done, held;
    if (pf == -2) {
      const char *e = getenv("MT3DX_PAUSEAT");
      pf = e ? atoi(e) : 0;
      if (e && strchr(e, ':')) choice = atoi(strchr(e, ':') + 1);
    }
    if (pf > 0 && !G.vs_race && !movie) {
      if (!G.paused && !done && G.race_frames == pf) G.hud.pause_pressed = 1, done = 1, held = 0;
      if (G.paused && choice >= 10 && ++held == 60) menu_pause_select(&G.menu, choice - 10); /* (10 + k: k chosen, not decided) */
      else if (G.paused && choice >= 0 && choice < 10 && ++held == 180) menu_pause_choose(&G.menu, choice);
    }
  }
  if (!movie && G.hud.pause_pressed && !G.paused && !G.menu.finish && G.car.race.state == CAR_RACE_RUN) {
    G.paused = 1;
    hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h); /* let go of the pedals and the wheel */
    menu_pause_open(&G.menu);
    G.menu.pause.free_cam = freecam_available(); /* (Full, a race of one's own: the FREE CAM pill) */
    G.menu.pause.replay = replay_available(); /* (and its REPLAY pill, once there is something to watch) */
  }
  { /* test: MT3DX_FREECAM=<frame>[:mode[:moving[:hidden]]] opens the Free Cam at a race's frame n (mode 0 drone, 1 orbit, 2 follow) */
    static int ff = -2, fmode, fmoving, fhidden;
    if (ff == -2) {
      const char *e = getenv("MT3DX_FREECAM");
      ff = e ? atoi(e) : 0;
      if (e && strchr(e, ':')) {
        const char *q = strchr(e, ':') + 1;
        fmode = atoi(q);
        if (strchr(q, ':')) fmoving = atoi(strchr(q, ':') + 1), fhidden = strchr(strchr(q, ':') + 1, ':') ? atoi(strchr(strchr(q, ':') + 1, ':') + 1) : 0;
      }
    }
    if (ff > 0 && !movie && !freecam_active() && !G.paused && G.race_frames == ff && G.car.race.state == CAR_RACE_RUN && freecam_available()) {
      freecam_enter();
      freecam_test(fmode, fmoving, fhidden, getenv("MT3DX_FREECAM_AUTO") ? atoi(getenv("MT3DX_FREECAM_AUTO")) : 0);
    }
  }
#ifndef FURA_LITE
  { /* test: MT3DX_REPLAY=<frame>[:camera[:seconds]] opens the replay at a race's frame n (camera 0 drone, 1 orbit, 2 follow, 3 driven, 4 trackside), paused at that time in it */
    static int rf = -2, rcam = 3;
    static float rsec = -1.0f;
    if (rf == -2) {
      const char *e = getenv("MT3DX_REPLAY");
      rf = e ? atoi(e) : 0;
      if (e && strchr(e, ':')) {
        rcam = atoi(strchr(e, ':') + 1);
        if (strchr(strchr(e, ':') + 1, ':')) rsec = (float)atof(strchr(strchr(e, ':') + 1, ':') + 1);
      }
    }
    if (rf > 0 && !movie && !freecam_active() && !G.paused && G.race_frames == rf && G.car.race.state == CAR_RACE_RUN && replay_available()) {
      replay_enter();
      freecam_test(rcam, 0, 0, 0);
      if (rsec >= 0.0f) freecam_replay_seek(rsec);
    }
    static int leave_after = -2, open_calls;
    if (leave_after == -2) leave_after = getenv("MT3DX_REPLAY_LEAVE") ? atoi(getenv("MT3DX_REPLAY_LEAVE")) : -1; /* (frames after it opened: the EXIT pill's press) */
    if (freecam_replay_active() && leave_after >= 0 && ++open_calls == leave_after) freecam_request_exit();
  }
#endif
  { /* test: MT3DX_LEAVE_AFTER=n leaves a race for the menus after n seconds, as the pause menu's YES does (races on end, one after another with MT3DX_SCRIPT) */
    static int after = -1;
    static double t0;
    if (after < 0) after = getenv("MT3DX_LEAVE_AFTER") ? atoi(getenv("MT3DX_LEAVE_AFTER")) : 0;
    if (after > 0 && !movie && !G.paused) {
      if (G.race_frames == 0) t0 = now_ms();
      else if (now_ms() - t0 > after * 1000.0) {
        fprintf(stderr, "test: leaving the race after %d s\n", after);
        G.story_race = 0;
        car_carry_gear(0);
        hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h);
        G.in_menu = 1;
        if (G.perf) fflush(G.perf);
        menu_frame(0, frame_start);
        return;
      }
    }
  }
  /* a versus finished under the pause menu (the autopilot drove it home, or the race ended for everyone): the menu closed, so the result screen takes the
   * input (issue 132: it stayed paused over the result, a soft lock) */
  if (G.paused && G.vs_race && (G.menu.finish || G.car.race.state != CAR_RACE_RUN)) {
    fprintf(stderr, "versus: the race ended under the pause menu: closed\n");
    G.paused = 0, G.hud.pause_pressed = 0;
    memset(&G.menu.pause, 0, sizeof G.menu.pause);
  }
  if (G.paused) {
    snd_quiet();
    int r = menu_pause_update(&G.menu, menu_dt(dt));
    if (r == MENU_LEAVE) {
      /* the screen is white: on to the menus, which come out of it (a story select starts
       * over from its first race) */
      G.paused = 0;
      G.story_race = 0;
      car_carry_gear(0);
      car_lab_reset();
      freeroam_cleanup();
      hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h);
      if (G.menu.lab_active && G.menu.screen != MENU_FREEROAM) menu_lab_open(&G.menu);
      G.in_menu = 1;
      if (G.perf) fflush(G.perf);
      menu_frame(0, frame_start);
      return;
    }
    if (r == MENU_RESTART) {
      if (G.fr_active && G.fr_custom_map) {
        G.paused = 0;
        G.hud.pause_pressed = 0;
        if (G.track_on) { /* a track: the start again, the timer cleared */
          track_run_begin(&G.track_pk);
          car_custom_map_teleport(G.track_start, G.track_start[3]);
        }
        car_custom_map_reset();
        cam_toast_text("RESET TO ROAD");
        return;
      }
      /* the screen is black: the race again from its start, as the menus started it (the same course, car, rivals and time zone; a story select from
       * its first race, a 10-in-a-row from its first rival); nothing of this run counts (no result, no records, the win streak as it was) */
      fprintf(stderr, "race: restarted from the pause menu\n");
      G.paused = 0, G.hud.pause_pressed = 0;
      G.story_race = 0;
      car_carry_gear(0);
      car_lab_reset();
      hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h);
      G.in_menu = 1;
      G.restart = 1;
      G.bgm_gap = 1;
      if (G.perf) fflush(G.perf);
      menu_frame(0, frame_start);
      return;
    }
    if (r == MENU_RESUME) G.paused = 0, G.hud.pause_pressed = 0;
    if (r == MENU_FREECAM) {
      G.paused = 0, G.hud.pause_pressed = 0;
      freecam_enter();
    }
    if (r == MENU_REPLAY) {
      G.paused = 0, G.hud.pause_pressed = 0;
      replay_enter();
    }
  }
  if (freecam_active()) { /* the Free Cam: its controls once a frame, frozen or not; it closes with the race's run */
    if (G.car.race.state != CAR_RACE_RUN || G.menu.finish || G.in_menu || G.vs_race || G.local_phase != 0) {
      freecam_leave(0);
    } else {
      freecam_step(dt, &G.car, G.menu.axis_raw);
      if (freecam_replay_active()) replay_unpack(freecam_replay_t(), &G.car), run_replay(&G.car, dt);
      if (freecam_frozen()) snd_quiet();
      if (freecam_take_exit()) freecam_leave(1);
    }
  }
  /* the race's end, FINISH or TIME UP over the race running on, then white: the menus */
  /* (a story race's goal holds the finish's count while the rival's last line is up: goal_hold below) */
  if (G.menu.finish && !G.goal_hold && menu_finish_update(&G.menu, menu_dt(dt)) == MENU_LEAVE) {
    if (G.epilogue == 3) { /* (the movie held under the result: closed now) */
      car_movie_end();
      hud_demo_end();
      G.movie_len = 0;
      G.epilogue = 2;
    }
    snd_quiet();
    if (G.track_on || G.dlc_tier_a) freeroam_cleanup(); /* (a DLC course's run is over with its page) */
    car_lab_reset();
    hud_init(&G.hud, G.hud.screen_w, G.hud.screen_h);
    if (G.menu.lab_active && G.menu.screen != MENU_FREEROAM) menu_lab_open(&G.menu);
    G.in_menu = 1;
    if (G.perf) fflush(G.perf);
    menu_frame(0, frame_start);
    return;
  }

  /* input and simulation (the arcade's fixed 60 Hz frames) */
  car_input in;
  hud_options(0);
  G.hud.readout = G.menu.readout_on, G.hud.fps_on = G.menu.fps_on, G.hud.speed_mph = G.menu.speed_mph, G.hud.phys = G.menu.phys_on || phys_env(), car_phys_debug(G.hud.phys); /* (OPTION > HUD OPTIONS) */
  if (getenv("MT3DX_TUNE")) G.hud.tune_open = 1; /* tests: the steering filter's panel open */
  if (getenv("MT3DX_READOUT")) G.hud.readout = 1; /* (tests: the input readout on) */
  G.hud.filt_on = G.menu.filter_on, G.hud.filt_smooth = G.menu.filter_smooth, G.hud.filt_counter = G.menu.filter_counter;
  steer_options();
  /* The keys and pad axes as they really are, every race frame. The pause lets go of them (hud_init) and presses made while the race
   * was not taking input (the pause, a beaten 10-in-a-row rival's still) are dropped, and no event comes for a pedal that is still
   * down: the gas had to be lifted and pressed again. */
  G.hud.kb = kb_phys;
  /* test: WMMT_TEST_DRIVE holds the gas and swings the wheel left and right every 2 s once the race runs (smoke, tyre marks) */
  static int drive = -1, tick;
  if (drive < 0) drive = getenv("WMMT_TEST_DRIVE") != NULL;
  if (drive && app_racing() && G.car.race.countdown <= 0.0f) {
    ++tick;
    G.hud.kb &= ~(HUD_KB_LEFT | HUD_KB_RIGHT);
    G.hud.kb |= HUD_KB_ACCEL | ((tick / 120) % 2 ? HUD_KB_LEFT : HUD_KB_RIGHT);
  }
  { /* test: MT3DX_RELEASE_TEST=f holds the gas, then from race frame f steers right for 50 frames and lets go for 190, over and over (STEERING AUTO-CENTER's
     * settling, with MT3DX_PHYSLOG) */
    static int rt = -2;
    if (rt == -2) rt = getenv("MT3DX_RELEASE_TEST") ? atoi(getenv("MT3DX_RELEASE_TEST")) : -1;
    if (rt >= 0 && app_racing() && G.car.race.countdown <= 0.0f) {
      G.hud.kb |= HUD_KB_ACCEL;
      const int q = G.race_frames - rt;
      if (q >= 0 && q % 240 < 50) G.hud.kb |= HUD_KB_RIGHT;
    }
  }
  memcpy(G.hud.ax_raw, G.menu.axis_raw, sizeof G.hud.ax_raw);
  G.hud.ax_steer = bind_axis_value(BA_STEER, G.hud.ax_raw); /* the pad's axes, through their bindings */
  G.hud.ax_gas = bind_axis_value(BA_GAS, G.hud.ax_raw);
  G.hud.ax_brake = bind_axis_value(BA_BRAKE, G.hud.ax_raw);
  hud_input(&G.hud, &in);
  if (freecam_active()) memset(&in, 0, sizeof in); /* (the pad and keys fly the camera: the car is driven by AUTO or left to coast) */
  { /* test: MT3DX_ROOF=1 starts in the roof view; MT3DX_CAM=0..7 starts in ARCADE/DYNAMIC/ACTION/NOHESI/DRIFT/DRONE/HOOD/BUMPER */
    static int roof_done;
    if (getenv("MT3DX_ROOF") && !roof_done && app_racing()) roof_done = 1, G.camera = CAM_CYCLE_COUNT - 1, car_view(CAR_VIEW_ROOF);
    const char *cam_env = getenv("MT3DX_CAM");
    if (cam_env && !roof_done && app_racing()) {
      int ci = atoi(cam_env) % CAM_CYCLE_COUNT;
      if (ci < 0) ci = 0;
      roof_done = 1;
      G.camera = ci;
      car_view(CAM_CYCLE_VIEW[ci]);
    }
  }
  { /* test: MT3DX_CAMTOGGLE=n presses the camera key at the race's frame n */
    static int tg = -2;
    if (tg == -2) tg = getenv("MT3DX_CAMTOGGLE") ? atoi(getenv("MT3DX_CAMTOGGLE")) : -1;
    if (tg >= 0 && app_racing() && G.race_frames == tg) G.hud.camera_pressed++;
  }
#ifndef FURA_LITE
  car_chase_feel(G.menu.chase_feel);
  car_chase_dist(chase_dist_eff());
#endif
  if (G.hud.camera_pressed) {
    car_cinematic_clear();
    G.camera = (G.camera + 1) % CAM_CYCLE_COUNT;
    car_view(CAM_CYCLE_VIEW[G.camera]);
#ifndef FURA_LITE
    cam_toast_show(G.camera);
#endif
    G.hud.camera_pressed = 0;
  }
  if (G.hud.trans_pressed) {
    /* the arcade fixes the gearbox for a race; here it switches on the move */
    G.menu.manual ^= 1;
    car_set_manual(&G.car, G.menu.manual);
    garage_save();
    G.hud.trans_pressed = 0;
  }
  /* One arcade frame per display frame: dt comes from vsync-aligned timestamps, so
   * rounding it counts the vsyncs that went by. (An accumulator drifting around 1/60 s now
   * and then ran no step one frame and two the next, a visible hitch.) */
  double t0 = now_ms();
  if (G.race_frames == 0) G.interp = want_smooth() && !ending, G.interp_acc = 0, pose_prev_ok = 0; /* (a race is drawn smooth or not from its first frame to its last) */
  if (G.race_frames == 0) stagefx_start(G.track_zone == 1, G.track_city == CAR_NAGOYA); /* (nothing going by yet; the night's models at night) */
  int steps;
  if (G.interp) { /* smooth motion: the steps on the clock's time, the picture blended between the last two (a versus client's clock a little fast or slow to follow the host's) */
    G.interp_acc += frame_time(dt) * 60.0f * vs_rate();
    steps = (int)G.interp_acc;
    G.interp_acc -= (float)steps;
    if (steps > 4) steps = 4, G.interp_acc = 0; /* (after a hitch: no catching up for ever) */
    fast_display = 1;
  } else {
    const car_lab_cfg *lab = car_lab_get();
    steps = arcade_steps(lab->active ? dt * lab->sim_speed : dt);
    /* Out of a run of catch-up frames: a frame late by a refresh runs two steps the next, and two steps (the physics' twice, some 7 ms on
     * the Retroid) with a frame grown heavy could cost more than the refresh too: late again, two steps again, 30 fps for the rest of the race
     * though one step a frame fitted (a story race on Tokyo's night, 13 ms a frame with one step, 19 with two). After three such frames in
     * a row one runs a single step: the game gives up a 60th of a second once and is back at one step a frame. A device that cannot keep 60
     * at all tries it again only every 2 s (at most a 120th of the game's time given up). Not in a versus: it keeps the others' pace. */
    static int catchup, since_drop = 1000;
    since_drop++;
    catchup = steps >= 2 ? catchup + 1 : 0;
    if (catchup >= 3 && since_drop >= 120 && !G.vs_race && !fast_display && !getenv("MT3DX_NOBREAK")) {
      if (G.perf) fprintf(G.perf, "%7.2fs frame rate: %d frames in a row ran %d steps: one step this frame, to get back to one a frame\n",
                          G.race_time, catchup, steps);
      fprintf(stderr, "frame rate: %d frames in a row ran %d steps at %.1f s: one step this frame, to get back to one a frame\n", catchup, steps,
              (double)G.race_time);
      steps = 1, catchup = 0, since_drop = 0;
    }
  }
  /* the first frames' dt holds the race start and its first draw, not driving time */
  if ((steps < 1 && !fast_display && !(car_lab_get()->active && car_lab_get()->sim_speed < 0.95f)) || G.race_frames < 2) steps = 1;
  if ((G.paused && !G.vs_race) || freecam_frozen()) steps = 0; /* a versus runs on with the others under it */
  G.car.lamp_tick += (unsigned)steps;
  if (G.period_in > 0) G.period_in -= steps;
  if (movie) { /* clRaceThread::race: the movie's frames, then the race */
    for (int i = 0; i < steps && G.movie_len > 0; ++i) {
      /* its show's frame first: while that holds the movie (clEffectTable +0x1e0), the movie's
       * time stands and its picture with it (clGraphicFreezeCallback) */
      if (hud_demo_step()) {
        if (G.interp) pose_get(&G.car, &pose_prev), pose_prev_ok = 1; /* (it stands still: nothing to blend towards) */
        /* (the movie after the last race ends held, its picture negated, with nothing to let it go: the result comes over it after a while,
         * the held picture, the Devil Z in it, staying under the result as in the arcade (issue 108): epilogue 3, the race's end back for the
         * result, the movie closed as the result leaves) */
        if (G.epilogue == 1 && hud_demo_held_last() && ++G.epi_hold >= EPI_HOLD) {
          G.epilogue = 3;
          G.car.race = G.epi_race;
          break;
        }
        continue;
      }
      if (ending && G.movie_frame + 1.0f >= G.movie_len) break; /* (held at its last frame) */
      if (G.interp && i == steps - 1) pose_get(&G.car, &pose_prev), pose_prev_ok = 1; /* (smooth motion: the state the movie's last step starts from) */
      G.movie_frame += 1.0f;
      if (G.movie_frame >= G.movie_len) movie_close();
      else car_movie_update(&G.car, G.movie_frame);
    }
    steps = 0;
  } else if (G.movie_in > 0) {
    G.movie_in -= steps;
  }
  int frozen = G.ten_freeze > 0;
  if (frozen) {
    G.ten_freeze -= steps;
    hud_ten_cutin(&G.car.race, steps);
    steps = 0;
    if (G.ten_freeze <= 0 && !G.ten_bgm_off) {
      G.ten_white = 1; /* more rivals: white out */
      G.ten_bgm_round = G.car.race.ten_beaten; /* (the next loop crossfades in with it, as the arcade's does) */
    }
  }
  steps = vs_pace(steps);
  /* A story race's goal (issue 11, the reference video's 351 s): the screen negated and the game held while the rival's last line is said (the win's or the
   * loss's, with its face), the cut-in's own steps run on; then the picture is as it was and the goal camera plays on to the result. */
  {
    const int goal = G.rival >= 0 && G.menu.game == MENU_GAME_STORY && G.menu.finish && G.menu.finish_goal &&
                     (G.menu.finish_story == 1 || G.menu.finish_story == 2) && G.car.race.state == CAR_RACE_GOAL &&
                     G.epilogue != 3; /* (not over the movie after the last race held negated: its own negation would undo that one, issue 108) */
    if (!goal) G.goal_hold = G.goal_held = 0;
    else if (!G.goal_held) {
      if (!G.goal_hold) G.goal_hold = 1;
      for (int i = 0; i < steps; ++i) {
        car_cutin_update();
        hud_story_cut_step();
        ++G.goal_hold;
      }
      steps = 0;
      if ((G.goal_hold > 60 && !hud_story_cut_busy()) || G.goal_hold > 480) G.goal_hold = 0, G.goal_held = 1;
    }
  }
  /* A shift is a press, and on a display faster than 60 Hz (the AYN Thor's 120) a frame in 2 runs no arcade step: the press hud_input took from the
   * keys went with that frame. It waits for the next step instead (not through a pause, which runs none). */
  static int pend_up, pend_down, pend_gear;
  if (G.paused) pend_up = pend_down = pend_gear = 0;
  pend_up |= in.shift_up, pend_down |= in.shift_down;
  if (in.gear) pend_gear = in.gear;
  in.shift_up = pend_up, in.shift_down = pend_down, in.gear = pend_gear;
  { static int ev = -2; if (ev == -2) ev = getenv("MT3DX_SHAKE") ? atoi(getenv("MT3DX_SHAKE")) : -1; int sh = ev >= 0 ? ev : G.menu.cam_shake; /* (the roof view is the arcade's own camera in smooth motion too: not blended between steps (interp_alpha below), and not held on the car, so its shake is as at 60 Hz, by this option) */ car_shake(sh), car_shake_slow(0), car_cam_split(G.interp); } /* (MT3DX_SHAKE=n: this run's camera shake, whatever the option says) */
  if (G.flash_on && (G.car.lamp_tick - G.flash_t0) / 6 >= 6) G.flash_on = 0; /* (three blinks of 0.2 s: off 0.1 s, on 0.1 s) */
  in.flash = G.flash_on && !G.paused && ((G.car.lamp_tick - G.flash_t0) / 6) % 2 == 0;
  for (int i = 0; i < steps; ++i) {
    if (G.interp && i == steps - 1) pose_get(&G.car, &pose_prev), pose_prev_ok = 1; /* (the state the last step starts from) */
    if (G.ten_white && ++G.ten_white > 1 + TEN_WHITE_HOLD + TEN_WHITE_FADE) G.ten_white = 0;
    { /* test: MT3DX_WARPTEST=n puts the car back at its first point at the race's frame n, at its speed (up to 120 km/h), as a cutscene's restart does: the gear must stay */
      static int warp = -2;
      if (warp == -2) warp = getenv("MT3DX_WARPTEST") ? atoi(getenv("MT3DX_WARPTEST")) : -1;
      if (warp > 0 && G.race_frames == warp && i == 0) fprintf(stderr, "warp test: car_reset at frame %d\n", warp), car_reset(&G.car);
    }
    if (bench_on() || (freecam_auto() == FC_AUTO_CPU && !(G.vs_race && G.menu.vs.ai_driver > 0))) { /* the Free Cam's AUTO: CPU (and the benchmark's driver), the versus AI driver's step on its own slot */
      car_input ai_in;
      const int level = bench_on() ? AI_ACE : freecam_cpu_diff();
      if (G.fc_ai_diff != level) {
        G.fc_ai_diff = level;
        ai_reset(&G.fc_ai, 0, G.fc_ai_diff, bench_on() ? BENCH_SEED : (unsigned)time(NULL) ^ 0xFC0A1u);
        G.fc_gas = 0.0f;
      }
      ai_drive(&G.fc_ai, &ai_in);
      /* the gas eased (up slower than down), so the CPU does not snap it on and off (the exhaust and turbo sounds); the brake is as it asks */
      G.fc_gas += fminf(0.05f, fmaxf(-0.1f, ai_in.throttle - G.fc_gas));
      ai_in.throttle = G.fc_gas;
      car_set_ai_pilot(1);
      car_autopilot(0);
      car_update(&G.car, &ai_in);
    } else if (G.vs_race && G.menu.vs.ai_driver > 0 && !G.paused) {
      car_input ai_in;
      ai_drive(&G.vs_ai, &ai_in);
      car_set_ai_pilot(1);
      car_autopilot(0);
      car_update(&G.car, &ai_in);
      if (G.vs_ai.ticks > 0 && G.vs_ai.ticks % 300 == 0) {
        fprintf(stderr, "vs_ai t=%ds pcb=%d diff=%s avg=%.1f peak=%.1f cur=%.1f rem=%.0fm rtt=%.0fms esc=%d st=%.3f\n",
                G.vs_ai.ticks / 60, G.vs_go.pcb, ai_diff_name(G.vs_ai.diff),
                (double)(G.vs_ai.speed_sum / (float)G.vs_ai.ticks) * 3.6,
                (double)G.vs_ai.speed_peak * 3.6, (double)fabsf(car_kmh(&G.car)),
                (double)G.car.race.remain, net_rtt_ms(), G.vs_ai.escape_count,
                (double)(G.vs_ai.steer_abs_sum / (float)G.vs_ai.ticks));
      }
    } else {
      car_set_ai_pilot(0);
      static int autop_test = -1; /* (test: MT3DX_AUTOPILOT=1 it drives every race, for screenshots along a course) */
      if (autop_test < 0) autop_test = getenv("MT3DX_AUTOPILOT") && atoi(getenv("MT3DX_AUTOPILOT")) != 0;
      /* (test: MT3DX_AUTOPILOT="<from> <to>" in seconds of the race: the pilot only then, as a paused versus, issue 178) */
      static float ap_from = -2, ap_to;
      if (ap_from == -2) {
        const char *e = getenv("MT3DX_AUTOPILOT");
        if (!e || sscanf(e, "%f %f", &ap_from, &ap_to) != 2) ap_from = -1;
      }
      const float rs = (float)G.race_frames / 60.0f;
      const int win = ap_from >= 0 ? rs >= ap_from && rs < ap_to : autop_test && G.race_frames > 0;
      car_autopilot(freecam_auto() == FC_AUTO_PILOT ? 2 : (G.paused && G.vs_race) || win); /* (a versus runs on under its pause menu: the pilot drives it; so does the Free Cam's AUTO: PILOT) */
      if (getenv("MT3DX_SPEEDLOG") && G.race_frames > 0 && G.race_frames % 60 == 0 && i == 0)
        fprintf(stderr, "speedlog: %.0f s %.1f km/h\n", (double)rs, (double)(G.car.speed * 3.6f));
      car_update(&G.car, &in);
    }
    pend_up = pend_down = pend_gear = 0;
    bench_step(&G.car.race);
#ifndef FURA_LITE
    if (G.menu.replay_on && !G.vs_race && G.local_phase == 0 && !G.menu.lab_active && !G.paused && !G.menu.finish && !movie && !freecam_active()) replay_record(&G.car);
#endif
    pace_step();
    track_frame();
    haptic_set_levels(G.menu.rum);
    haptic_step(&G.car, G.car.race.play_state == 2 && G.car.race.countdown <= 0.0f && app_racing());
    ffb_step(&G.car, G.car.race.play_state == 2 && G.car.race.countdown <= 0.0f && app_racing() && !G.paused);
    in.shift_up = in.shift_down = in.gear = 0;
    vs_contact_log();
    /* clCarEffectManager::update's sparks, exhaust backfire, tire marks & smoke (scaled when Lab active) */
    const car_lab_cfg *lab_fx = car_lab_get();
    float fx_own_s = lab_fx->active ? lab_fx->car_scale : 1.0f;
    float fx_oth_s = lab_fx->active ? lab_fx->traffic_scale : 1.0f;
    if (fx_own_s != 1.0f) {
      float sb[16];
      car_effect se;
      lab_scale_body(G.car.body, fx_own_s, sb);
      lab_scale_effect(G.car.body, &G.car.effect, fx_own_s, CARDB_TYRES[cardb_base_pack(G.race_pack)][2] * 0.01f, &se);
      spark_step(0, sb, run_is(G.race_model) ? NULL : &se);
    } else {
      spark_step(0, G.car.body, run_is(G.race_model) ? NULL : &G.car.effect); /* (a character leaves no sparks, smoke or tyre marks) */
    }
    run_step(0, G.race_model, G.car.body, 1.0f / 60.0f, 0, &G.car.foot);
    if (!G.fr_custom_map) {
      junction_step(&G.car.race, (G.vs_race || G.menu.vs.free) && G.car.race.play_state == 2 && G.car.race.countdown <= 0.0f);
      stagefx_player(car_kmh(&G.car), G.menu.game == MENU_GAME_TA && G.rival < 0 && !G.vs_race && !G.n_ten ? car_course_id(G.race_course) : -1,
                     sqrtf(G.car.effect.vel[0] * G.car.effect.vel[0] + G.car.effect.vel[1] * G.car.effect.vel[1] + G.car.effect.vel[2] * G.car.effect.vel[2])); /* (the speed cameras', the shooting stars' and the Hakone birds' speeds) */
      stagefx_step(G.car.race.play_state == 2, G.car.race.place, G.car.race.place_at, G.car.body + 12); /* (clStageEffectObjectManager::update: the place wakes what goes by) */
      if (stagefx_orvis_fired() && G.menu.orvis_on) hud_orvis_flash(); /* (a speed camera passed fast enough; GAMEPLAY > SPEED CAMERA FLASH, issue 100) */
    }
    for (int k = 0; k < CAR_RIVALS; ++k) {
      if (fx_oth_s != 1.0f && G.car.rival_shown[k]) {
        float sb[16];
        car_effect se;
        lab_scale_body(G.car.rival_body[k], fx_oth_s, sb);
        lab_scale_effect(G.car.rival_body[k], &G.car.rival_effect[k], fx_oth_s, 3.0f, &se);
        spark_step(1 + k, sb, &se);
      } else {
        spark_step(1 + k, G.car.rival_body[k], G.car.rival_shown[k] && !run_is(G.rival_model[k]) ? &G.car.rival_effect[k] : NULL);
      }
      if (G.car.rival_shown[k]) run_step(1 + k, G.rival_model[k], G.car.rival_body[k], 1.0f / 60.0f, 0, NULL);
    }
    static unsigned fd_steps; /* (free drive's log, every 10 s of steps) */
    /* FREE DRIVE's road: its GO's 99 km (net.c's most) made 999 once it runs, and again whenever under 10 km are left (test: MT3DX_FREEGOAL=<km> the first) */
    static int fd_goal; /* (this run's goal moves) */
    if (!MENU_VS_SOLO(&G.menu) || G.car.race.play_state < 2) fd_goal = 0;
    else if (G.car.race.play_state == 2 && (!fd_goal || G.car.race.remain < 10000.0f))
      car_goal_ahead(!fd_goal++ && getenv("MT3DX_FREEGOAL") ? (float)atof(getenv("MT3DX_FREEGOAL")) : 999.0f);
    if (MENU_VS_SOLO(&G.menu) && ++fd_steps % 600 == 300) fprintf(stderr, "free drive: %d traffic cars, %.1f km to the goal\n", G.car.n_traffic, (double)G.car.race.remain / 1000.0);
    static int km_log = -1, km_steps; /* (test: MT3DX_KMLOG=1 the km left and the car's place every second of a race) */
    if (km_log < 0) km_log = getenv("MT3DX_KMLOG") != NULL;
    if (km_log && ++km_steps % 60 == 0)
      fprintf(stderr, "km: %.2f left, car %.0f %.0f %.0f, %.1f s\n", (double)G.car.race.remain / 1000.0, G.car.pos[0], G.car.pos[1], G.car.pos[2],
              now_ms() / 1000.0), fprintf(stderr, "fov: view %d ps %d %.2f across\n", G.car.view, G.car.race.play_state, G.car.cam_fov * 57.29578);
    static int jct_was; /* (a versus' junctions: when each is up for deciding and which way it went) */
    if ((G.vs_race || MENU_VS_SOLO(&G.menu)) && G.car.race.jct_state != jct_was) {
      jct_was = G.car.race.jct_state;
      fprintf(stderr, "versus junction: state %d (areas %d %d), %.2f km to the goal\n", jct_was, G.car.race.jct_area[0], G.car.race.jct_area[1],
              (double)G.car.race.remain / 1000.0);
    }
    /* the tail lamps' trails (CTailLampTrail, each car's lamp source: clRaceThread::race lets them make trail while racing) */
    if (G.menu.trail_on) {
      static int trail_view;
      const int trail_cam = G.car.cinematic ? -1 : G.car.view; /* (SHOWCASE cuts from place to place: none while it has the camera) */
      if (trail_cam != trail_view) trail_view = trail_cam, trail_reset(); /* (they are kept in the camera's space: a change of view starts them again) */
      trail_step(0, G.car.body, G.race_pack, G.aero_set, G.car.cam_view, 0); /* (not the player's own car: only the others leave trails) */
      for (int k = 0; k < CAR_RIVALS && 1 + k < TRAIL_SLOTS; ++k) {
        float tb[16];
        const float *rb = G.car.rival_body[k];
        if (fx_oth_s != 1.0f && G.car.rival_shown[k]) { lab_scale_body(rb, fx_oth_s, tb); rb = tb; }
        trail_step(1 + k, rb, G.rival_pack[k], G.dressed ? G.rival_dress[k].aero : 0, G.car.cam_view,
                   G.car.rival_shown[k] && G.rival_model[k] && k < G.n_rival && !G.car.cinematic);
      }
    }
    hud_ten_cutin(&G.car.race, 1);
    car_cutin_update();
    hud_story_cut_step();
    /* clRaceThread::race on a 10-in-a-row rival beaten (play state 9, one arcade frame): the
     * picture stands still 60 frames (the graphics on clGraphicFreezeCallback, nothing run),
     * colours inverted (clGraphicFrame +0x174, neg.cg), with cutin2 (SE 0x4c) and the beaten
     * one's line coming up (Cut::clCutIn::Update each frame); after the last rival the BGM
     * stops (clAudio::stopStream) */
    if (G.n_ten && G.car.race.play_state == 9 && !G.ten_beaten_on) {
      G.ten_beaten_on = 1;
      G.ten_freeze = 60;
      snd_menu(SND_BEATEN);
      G.ten_mute = 1; /* (the car goes quiet with the still) */
      if (G.car.race.ten_beaten >= G.n_ten) G.ten_bgm_off = 1;
      break;
    }
    if (G.car.race.play_state != 9) G.ten_beaten_on = 0;
  }
  if (!G.paused && !frozen && !movie && !freecam_frozen()) { /* (a frozen Free Cam scene: nothing but the music) */
    float pan = 0.0f, gain = 1.0f;
#ifndef FURA_LITE
    const int fc = freecam_active(); /* (the car heard from where the Free Cam is) */
    snd_ear(fc ? fc_ear_view : NULL, fc_ear_pos);
    if (fc) gain = snd_level_at(snd_from_ear(G.car.body + 12, &pan), 1);
#endif
    snd_update_p(0, &G.car, &in, dt, pan, gain);
  }
  /* the 10-in-a-row's car sound: off from the start and from each beaten rival, back on a little after the 2 of the next countdown (the 2 shows from 2.9 s left); after the
   * last rival it stays off till the menus */
  if (G.n_ten && !G.in_menu) {
    const car_race *cr = &G.car.race;
    if (G.ten_mute && !G.ten_bgm_off && cr->countdown > 0.0f && cr->countdown <= 2.65f && G.ten_freeze <= 0) G.ten_mute = 0;
    snd_car_mute(G.ten_mute || G.ten_bgm_off);
    if (getenv("MT3DX_LOG")) {
      static int was = -1;
      int now = G.ten_mute || G.ten_bgm_off;
      if (now != was) fprintf(stderr, "ten car sound %s (countdown %.2f, beaten %d)\n", now ? "off" : "on", (double)cr->countdown, cr->ten_beaten), was = now;
    }
  } else {
    snd_car_mute(G.menu.finish || G.epilogue == 1 || G.epilogue == 3 || /* (and through the movie after the last race, issue 108: it clears the car's race) */
                 (!G.in_menu && G.car.race.play_state == 2 && G.car.race.countdown <= 0.0f && G.car.race.remain <= 0.0f)); /* (the car goes quiet as the line is crossed, as in the 10-in-a-row; the effects go on) */
  }
  /* the time attack console's sounds: TIME EXTEND at a checkpoint, the last seconds' ticks */
  car_race *race = &G.car.race;
  /* the 10-in-a-row's rival of the round */
  if (G.n_ten && race->ten_rival >= 0 && race->ten_rival < G.n_ten && G.ten_pack[race->ten_rival] >= 0) {
    G.rival_model[0] = car_pack(G.ten_pack[race->ten_rival]);
    G.rival_paint[0] = G.ten_paint[race->ten_rival];
    if (G.rival_pack[0] != G.ten_pack[race->ten_rival]) { /* (its pack too: the headlights' flares, the tail lamps' trails and the backfire's exhausts are
                                                          * the pack's, and they stayed the first rival's: Ogishima's low flares on every car after him) */
      G.rival_pack[0] = G.ten_pack[race->ten_rival];
      spark_backfire_car(1, G.rival_pack[0] < CARDB_NPACKS ? G.rival_pack[0] : -1, 0, 0);
      fprintf(stderr, "ten: rival %d is %s\n", race->ten_rival + 1, pack_name(G.rival_pack[0]));
    }
  }
  /* clRaceThread::race and changeTenRival as each rival is set up: approach2, the last's approach3 */
  if (G.n_ten && race->ten_rival >= 0 && race->ten_rival != G.ten_rival_on) {
    G.ten_rival_on = race->ten_rival;
    snd_menu(race->ten_rival == G.n_ten - 1 ? SND_APPROACH3 : SND_APPROACH2);
  }
  if (!movie) {
    if (race->extended > 0 && !car_timer_off()) { /* (TIME LIMIT off: no TIME EXTEND, the time stays 999) */
      snd_menu(SND_TIME_EXTEND);
      hud_time_extend(race->total);
    }
    race->extended = 0;
    int left = (int)race->time_left;
    /* (a second gone, as the clock counts: not a jump to 0 from a clock not yet set, as at a story cutscene's start, issue 144) */
    if (left == G.time_shown - 1 && left <= 9 && race->state != CAR_RACE_GOAL && !car_timer_off())
      snd_menu(left >= 5 ? SND_TIME_COUNT : SND_TIME_COUNT_LAST);
    G.time_shown = left;
    if (G.vs_race) {
      static int was_state = -99;
      if (race->play_state != was_state) fprintf(stderr, "versus: play state %d -> %d (remain %.0f m, rank %d, place %d, time left %.0f)\n", was_state, race->play_state, (double)race->remain, race->vs_rank, race->vs_place, (double)race->time_left);
      was_state = race->play_state;
    }
    /* the start's countdown (clStandardConsole::update -> clCountDownConsole::setCountDown):
     * (int)(the seconds left + 1/12) as it changes; 2 and 1 with start321, 0 (GO) with start_go */
    int count = race->countdown > 0.0f ? (int)(race->countdown + 1.0f / 12.0f) : 0;
    if (count != G.count_shown && count <= 2) snd_menu(count ? SND_START321 : SND_START_GO);
    G.count_shown = count;
    /* the route sign's sound (clSignConsole::draw): as it comes, and the blinking ones' every
     * 20 frames while they stay; turning2 for those, turning3 for the green arrows */
    int sign = (race->state == CAR_RACE_RUN && !G.fr_custom_map) ? race->sign : 0;
    if (sign != G.sign) {
      G.sign = sign;
      G.sign_t = 0;
    }
    if (G.sign > 0 && G.sign <= HUD_SIGNS && G.sign_t <= 0) {
      snd_menu(hud_sign_blinks(G.sign) ? SND_TURN2 : G.sign >= 12 ? SND_TURN3 : SND_TURN);
      G.sign_t = hud_sign_blinks(G.sign) ? 20 : 1 << 30;
    }
    G.sign_t -= steps;
  } else {
    race->extended = 0;
  }
  if (race->state == CAR_RACE_RUN && race->countdown <= 0.0f) {
    G.top_kmh = fmaxf(G.top_kmh, car_kmh(&G.car));
    if (getenv("MT3DX_OWNSEL") && G.menu.own_sel < 0 && G.menu.n_own > 0) G.menu.own_sel = atoi(getenv("MT3DX_OWNSEL")) % G.menu.n_own; /* test: a card in hand (the test saves have none) */
    /* the card's mileage */
    if (G.menu.own_sel >= 0 && G.menu.own_sel < G.menu.n_own) G.menu.own[G.menu.own_sel].odo += car_kmh(&G.car) / 3.6 * steps / 60.0;
  }
#ifdef WMMT_EGL
  if (getenv("WMMT_ST_END") && (G.rival >= 0 || G.vs_race) && !movie && G.race_frames > atoi(getenv("WMMT_ST_END")))
    race->over = race->won = 1; /* test: the story race won after this many frames */
#endif
  if (G.vs_race && G.vs_forfeit && G.vs_left_t > 120 && !race->over) race->vs_place = 1, race->over = 1; /* (every other machine left: the round ends, the one left the winner) */
  if (race->over && !G.menu.finish && !movie && story_epilogue_start(race)) movie = 1;
  if (race->over && !G.menu.finish && (!movie || G.epilogue == 3)) {
    int goal = race->state == CAR_RACE_GOAL;
    garage_save(); /* the mileage */
    menu_result res;
    if (G.vs_race) {
      /* the versus: its place (GetPlayResult) as the story's WIN or LOSE */
      /* (the place the game gives; at TIME UP, or with the others gone, by who is ahead: the cars in front of this one) */
      int place = race->vs_place > 0 ? race->vs_place : race->vs_rank + 1;
      if (place > G.vs_race + 1) place = G.vs_race + 1;
      menu_finish_open(&G.menu, goal, NULL);
      menu_finish_vs(&G.menu, place, G.vs_race + 1, !goal && !G.vs_forfeit);
      if (place == 1) G.menu.vs_wins_car[G.menu.maker][menu_slot(&G.menu)]++;
      int stars = menu_vs_stars(&G.menu, place, G.vs_race + 1);
      { int cw, sr; car_play_style(&cw, &sr); menu_vs_style(&G.menu, cw, sr); } /* (the card's play style: its aura's colour, issue 180) */
      fprintf(stderr, "versus: stars %d -> %d (%+d)\n", G.menu.star_from, G.menu.star_from + stars, stars);
      title_race_over(TITLE_VS, place == 1, race, G.race_course, 0);
      garage_save();
      fprintf(stderr, "versus: place %d of %d, %.2f s\n", place, G.vs_race + 1, race->total);
    } else if (G.gh_race) {
      if (getenv("MT3DX_GHOST_WIN")) race->won = getenv("MT3DX_GHOST_WIN")[0] != '0'; /* test: won (or lost with 0), whatever the ghost did */
      menu_finish_open(&G.menu, goal, NULL);
      menu_finish_ghost(&G.menu, race->won, race->gap, race->total);
      memset(&G.gh_res, 0, sizeof G.gh_res);
      G.gh_res.won = race->won, G.gh_res.rematch = G.menu.gb.rematch, G.gh_res.tutorial = G.menu.gb.tutorial;
      G.gh_res.metres = (int)fabsf(race->gap), G.gh_res.ms = (int)(race->total * 1000.0f);
      G.gh_res.me = G.menu.gb.me;
      G.gh_submit = 1;
      fprintf(stderr, "ghost battle: %s by %.1f m, %.2f s\n", race->won ? "WIN" : "LOSE", (double)race->gap, (double)race->total);
    } else if (G.rival >= 0 && G.menu.game == MENU_GAME_STORY) {
      /* a story race: WIN moves the story on, no time attack records */
      /* a select with a second race (clEffStoryType's periods: select 0 runs series 24, then 25
       * against the Z31 and the Blackbird) goes on to it; the last race's WIN moves the story on */
      int pick = G.menu.story_pick;
      if (getenv("MT3DX_STORY_WIN")) race->won = getenv("MT3DX_STORY_WIN")[0] != '0'; /* test: the race is won (or lost with 0), whatever the rival did */
      int next = race->won && RIVALDB[G.rival].select == pick ? story_next_race(pick, G.story_race) : -1;
      int fade = next >= 0 && pick >= 0 && pick < STORYRACE_SELECTS && G.story_race < 5 ? STORYRACE_FADE[pick][G.story_race] : 0;
      menu_finish_open(&G.menu, goal, NULL);
      menu_finish_story(&G.menu, race->won, next >= 0, race->gap, fade, race->total);
      if (next >= 0) {
        car_carry_gear(1);
        G.story_race++;
        menu_story_song(&G.menu, G.story_race);
      } else {
        G.story_race = 0;
        car_carry_gear(0);
        /* the points first: whether the episode was cleared before counts */
        int units = menu_story_points(&G.menu, race->won && RIVALDB[G.rival].select == pick);
        menu_story_lost(&G.menu, race->won && RIVALDB[G.rival].select == pick);
        fprintf(stderr, "story points: +%d units, gauge %d, tune due %d\n", units,
                G.menu.st_gauge[G.menu.maker][menu_slot(&G.menu)], G.menu.st_tune_due);
        /* no dress-up parts: the arcade's come from ghost battle only */
        int cleared = race->won && RIVALDB[G.rival].select == pick;
        if (cleared) {
          menu_story_clear(&G.menu, G.menu.story_n);
          menu_lvup_check(&G.menu);
        }
        /* getStorySuccessiveVictoryCount: the episodes won in a row */
        short *streak = &G.menu.st_streak_car[G.menu.maker][menu_slot(&G.menu)];
        *streak = cleared ? (short)(*streak < 30000 ? *streak + 1 : *streak) : 0;
        if (getenv("MT3DX_STORY_STREAK") && cleared) *streak = (short)atoi(getenv("MT3DX_STORY_STREAK")); /* test: this many wins in a row with this one */
        G.menu.finish_streak = *streak; /* (the WIN result's "N WINS") */
        title_race_over(TITLE_STORY, cleared, race, G.race_course, 0);
        garage_save();
        G.menu.garage_changed = 0;
      }
      fprintf(stderr, "story race: %s, select %d race %d, story div %d bits %05x\n", race->won ? "WIN" : "LOSE", pick,
              G.story_race, G.menu.st_div, G.menu.st_bits);
    } else if (G.n_ten) {
      /* the 10-in-a-row's end: clTenResult */
      float clean;
      int nt = getenv("WMMT_TEN_RES") ? sscanf(getenv("WMMT_TEN_RES"), "%d %d %f", &race->ten_beaten, &race->ten_medal, &clean) : 0; /* test: this end */
      if (nt >= 2) race->won = race->ten_medal > 0;
      if (nt == 3) memset(race->title_log, 0, sizeof race->title_log), memcpy(race->title_log + 0x2c, &clean, 4); /* (and a run log of no hits, its +0x3b0 this) */
      fprintf(stderr, "ten race: %s, %d rivals beaten, %.2f s, medal %d\n", race->won ? "CLEAR" : "OVER", race->ten_beaten,
              race->ten_now, race->ten_medal);
      /* clRaceThread::finiTen: all ten beaten outside the extend mode, the medal onto the card
       * when it beats the one there */
      signed char *best = &G.menu.ten_result[menu_ten_course(&G.menu)][G.menu.ten_level];
      menu_ten_before(&G.menu);
      if (race->won && race->ten_medal > *best) { /* (the 32-man level's too, for its titles, "<course>'s Ultimate Speed": TenFightMode_32NINNUKI asks for a 3 that was not there, issue 108) */
        *best = (signed char)race->ten_medal;
        if (G.menu.ten_level < 10) menu_lvup_check(&G.menu);
      }
      if (race->won && G.menu.ten_level < 10) menu_ten_cleared(&G.menu);
      title_race_over(TITLE_TEN, race->won, race, G.race_course, 0);
      garage_save();
      menu_finish_open(&G.menu, goal, NULL);
      int beaten = race->ten_beaten, medal = race->ten_medal;
      menu_finish_ten(&G.menu, beaten, race->ten_now, medal);
      if (getenv("WMMT_DRESS_WIN")) menu_dress_win(&G.menu, atoi(getenv("WMMT_DRESS_WIN"))); /* test: this many dress-up levels (they are won in Ghost Versus Battle) */
    } else {
      /* (every run counts, the traffic one too: a player who left it on never had a record kept) */
      if (goal && !G.track_on) records_goal(menu_ta_course(&G.menu), race, &res, !G.dlc_tier_a);
      if (goal && G.track_on) track_result(&res); /* (a DLC route is its own: the stock records and ranking stay as they were) */
#ifndef FURA_LITE
      if (goal && G.dlc_tier_a) { /* its own records on the page: the stock ones are not this route's */
        int ms = (int)(race->total * 1000.0f + 0.5f), prev = app_dlc_best_ms(G.dlc_course_id, G.car.own_gears != 0, NULL);
        int rec = dlc_time_put(G.dlc_course_id, G.car.own_gears != 0, ms, 0);
        float best = (float)(rec || prev <= 0 ? ms : prev) * 0.001f;
        res.course_record = res.car_record = res.personal = best;
        res.new_course = res.new_car = res.new_personal = rec;
        res.rank = 0;
        snprintf(res.name, sizeof res.name, "%s", G.dlc_course_name);
        fprintf(stderr, "course: Tier A %s finished in %.3f s%s\n", G.dlc_course_id, (double)race->total, rec ? " (record)" : "");
      }
#endif
      menu_finish_open(&G.menu, goal, goal ? &res : NULL);
      if (!G.track_on) { /* (a run with a modded car's own gears wins no title) */
        const int arcade = !G.car.own_gears;
        title_race_over(TITLE_TA, goal && arcade, race, arcade ? menu_ta_course(&G.menu) : -1, goal && arcade && res.rank == 1);
      }
      garage_save();
    }
  }
  if (G.gh_submit) ghost_submit_step();
  if (G.gh_race) ghost_link_frame();
  else if (!G.vs_race && G.vs_left_t && ++G.vs_left_t > 180) G.vs_left_t = 0; /* (time attack's place notice) */
  ta_online_frame(1); /* (a time attack's run goes as soon as it is in) */
  vs_lobby_frame(); /* (a public game stays listed through its races) */
  vs_traverse_frame();
  double t1 = now_ms();

  /* smooth motion: the poses drawn are the blend between the last two steps (put back below) */
  G.interp_alpha = G.interp && pose_prev_ok && !G.paused && !freecam_frozen() && !frozen && !G.goal_hold ? G.interp_acc : 1.0f; /* (the roof view too: its camera is blended without its shake, which is put back on as the newest step has it, car_cam_split) */ /* (a movie's cameras and cars too: its cuts are jumps, left as they are) */
  if (G.interp_alpha < 1.0f) {
    car_pose blended;
    pose_get(&G.car, &pose_real);
    pose_blend(&blended, &pose_prev, &pose_real, G.interp_alpha);
    pose_set(&G.car, &blended);
    pose_swapped = 1;
    /* what the effects keep to a car (the sparks, the smoke, the backfire) moves with it, and the tyre marks' newest section only as far on */
    float shift[SPARK_CARS][3];
    memset(shift, 0, sizeof shift);
    for (int j = 0; j < 3; ++j) shift[0][j] = blended.body[12 + j] - pose_real.body[12 + j];
    for (int k = 0; k < CAR_RIVALS; ++k)
      for (int j = 0; j < 3; ++j) shift[1 + k][j] = blended.rival_body[k][12 + j] - pose_real.rival_body[k][12 + j];
    spark_blend((const float(*)[3])shift, G.interp_alpha);
  }

  liv_frame();
  if (G.race_model)
    livery_make(G.race_pack, G.aero_set, chosen_color()->paint, G.menu.vinyl[G.menu.maker][menu_slot(&G.menu)], G.menu.bonnet[G.menu.maker][menu_slot(&G.menu)],
                G.menu.livery[G.menu.maker][menu_slot(&G.menu)], 0);
#ifndef FURA_LITE
  showcase_world();
#endif
  freecam_picture(&G.car, G.interp_alpha);
  draw_backmirror(&G.car, movie);

  /* render: into the radial blur's texture while the camera asks for it (or the sharpening) */
  int sharp = G.menu.sharp_on && !G.no_sharp;
  if (sharp && dt > 1.5f / 60.0f && G.race_frames > 2) G.sharp_rest = SHARP_REST;
  else if (G.sharp_rest > 0) G.sharp_rest--;
  if (sharp && G.sharp_rest > 0) G.sharp_rested++;
  render_sharpen(sharp && !G.sharp_rest ? SHARP_AMOUNT : 0.0f, sharp);
  int blurred = render_blur_begin(G.phone ? 0.0f : G.car.cam_blur * (float)G.menu.blur_pct * 0.1f, G.fb_w, G.fb_h); /* (SPEED BLUR, issue 86) */
  int scene_w = G.fb_w, scene_h = G.fb_h;
  if (blurred) render_blur_size(&scene_w, &scene_h);
  G.scene_w = scene_w, G.scene_h = scene_h;
  glViewport(0, 0, scene_w, scene_h);
  glClearColor(G.rp.fog_color[0], G.rp.fog_color[1], G.rp.fog_color[2], 1);
  glDepthMask(GL_TRUE);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

  /* the arcade's own camera: fixed to the car, with its sway */
  const car_state *c = &G.car;
  float aspect = (float)G.fb_w / (float)G.fb_h;
  /* the arcade's view across 4:3; a wider screen sees more at the sides */
  float fovy = 2.0f * atanf(tanf(c->cam_fov * 0.5f) / (4.0f / 3.0f));
  if (!CAM_CHASE() && !movie && G.menu.roof_fov > 0 && G.menu.roof_fov < MENU_ROOF_FOVS) fovy = MENU_ROOF_FOV[G.menu.roof_fov] * ((float)M_PI / 180.0f); /* (BUMPER CAMERA FOV, issue 83) */
  if (CAM_CHASE() && !movie && G.menu.chase_fov > 0 && G.menu.chase_fov < MENU_ROOF_FOVS) {
    /* (CHASE CAMERA FOV: the view's own is 73 degrees across; the close shots of a start and of a rival coming in zoom out from 10 or 35 to it, so the
     * option comes in with them: none up to 35, all of it at 73) */
    const float across = c->cam_fov * (180.0f / (float)M_PI), w = fminf(1.0f, fmaxf(0.0f, (across - 35.0f) / 38.0f));
    const float own = tanf(36.5f * ((float)M_PI / 180.0f)) / (4.0f / 3.0f), want = tanf(MENU_ROOF_FOV[G.menu.chase_fov] * ((float)M_PI / 360.0f));
    fovy = 2.0f * atanf(tanf(fovy * 0.5f) * powf(want / own, w));
  }
  mat4 proj = mat4_perspective(fovy, aspect, c->cam_near, G.view_far); /* (20000, the arcade's, unless DRAW DISTANCE is farther) */
  render_hq_view(c->cam_near, G.view_far, tanf(fovy * 0.5f) * aspect, tanf(fovy * 0.5f));
  mat4 view;
  memcpy(view.m, c->cam_view, sizeof view.m);
  const int shaken = !movie && c->view == CAR_VIEW_ROOF && c->cam_shake[0] > 0.5f && (c->cam_shake[0] != 1.0f || c->cam_shake[4] != 1.0f || c->cam_shake[8] != 1.0f || c->cam_shake[1] != 0.0f || c->cam_shake[2] != 0.0f || c->cam_shake[5] != 0.0f);
  if (shaken) {
    /* smooth motion's roof view: the shake on the blended camera, about its eye (R' = D R; the eye kept) */
    const float *D = c->cam_shake, *m = c->cam_view;
    for (int k = 0; k < 4; ++k)
      for (int r = 0; r < 3; ++r) view.m[4 * k + r] = D[3 * r] * m[4 * k] + D[3 * r + 1] * m[4 * k + 1] + D[3 * r + 2] * m[4 * k + 2];
  }
  mat4 vp = mat4_mul(proj, view);
  mat4 ident = mat4_identity();
  mat4 car_m;
  memcpy(car_m.m, c->body, sizeof car_m.m);

  /* clCourseArrow::setup hides only the groups the junction block table names; the rest
   * (the boards along a route, e.g. TkC1_In) always show */
  if (!G.arrow_table_ready) {
    for (int i = 0; i < G.n_arrows; ++i)
      for (int id = 1; id < CAR_JCT_BLOCKS; ++id) {
        const char *name = car_jct_block_name(id);
        if (name && same_name(G.arrow_names[i], name)) G.arrow_switched[i] = 1;
      }
    G.arrow_table_ready = 1;
  }
  for (int i = 0; i < G.n_arrows; ++i) G.arrow_visible[i] = !G.arrow_switched[i];
  /* plus the junction blocks the arcade shows for where the car is now */
  for (int k = 0; k < 2; ++k) {
    const char *name = car_jct_block_name(c->jct_block[k]);
    for (int i = 0; name && i < G.n_arrows; ++i)
      if (same_name(G.arrow_names[i], name)) G.arrow_visible[i] = 1;
  }
  /* clCourseArrow::update's Hakone: the board pointing up the pass (hk_for) once the car is
   * on its way out (place 0x3a, or 0x3d 100 m in), back down (hk_back) on the way home (0x3c,
   * or 0x3b 100 m in); kept till the next, both hidden at place 0 */
  if (G.track_city == CAR_HAKONE) {
    int pl = c->race.place;
    if (pl == 0) G.hk_arrow = 0;
    else if (pl == 0x3a || (pl == 0x3d && c->race.place_at * 0.001f >= 100.0f)) G.hk_arrow = 1;
    else if (pl == 0x3c || (pl == 0x3b && c->race.place_at * 0.001f >= 100.0f)) G.hk_arrow = 2;
    for (int i = 0; i < G.n_arrows; ++i) {
      if (same_name(G.arrow_names[i], "hk_for")) G.arrow_visible[i] = G.hk_arrow == 1;
      if (same_name(G.arrow_names[i], "hk_back")) G.arrow_visible[i] = G.hk_arrow == 2;
    }
  }
  G.rp.object_visible = G.arrow_visible;
  G.rp.n_objects = G.n_arrows;

  G.rp.draws = G.rp.triangles = G.rp.new_chunks = 0;
  G.rp.time += dt;
  double seg_t = now_ms();
#define SEG_END(k)                    \
  do {                                \
    double seg_now = now_ms();        \
    G.seg[k] = seg_now - seg_t;       \
    seg_t = seg_now;                  \
  } while (0)
  /* the sky box (SkyBoxModel), centred on the camera: no fog, behind everything */
  wpk_scene *sky = &G.sky[G.track_zone];
  if (sky->n_batch) {
    /* clGraphicFrame's far plane for the sky box's view: 600000 (0x49127c00, the views of
     * mask 1 and 8). Hakone's and Osaka's domes reach 555000 out: a nearer far plane cuts the
     * horizon straight ahead out of the sky, and the clear colour shows there, moving with the car */
    mat4 sky_vp = mat4_mul(mat4_perspective(fovy, aspect, 100.0f, 600000.0f), view);
    mat4 sky_m = mat4_identity();
    sky_m.m[12] = c->cam_pos[0];
    sky_m.m[13] = c->cam_pos[1] - SKY_DROP;
    sky_m.m[14] = c->cam_pos[2];
    const float sky_eye[3] = { 0, SKY_DROP, 0 };
    render_params sky_rp = { .fog_far = 2e9f, .fog_near = 1e9f, .range = { 1e9f, 1e9f, 1e9f } };
    memcpy(sky_rp.grade, G.rp.grade, sizeof sky_rp.grade);
    render_begin(&sky_rp);
    for (int pass = 0; pass < WPK_PASSES; ++pass) {
      render_blend_pass(pass == WPK_BLEND);
      wpk_draw(sky, &sky_vp, &sky_m, sky_eye, pass, &sky_rp);
    }
    render_blend_pass(0);
    if (!movie) { /* (the birds and the shooting stars: the arcade links them to the sky box's view, mask 1, drawn first and to 600000) */
      const mat4 sky_proj = mat4_perspective(fovy, aspect, 100.0f, 600000.0f);
      stagefx_draw_sky(&sky_proj, &view, G.interp ? G.interp_alpha : 1.0f, &sky_rp);
    }
    /* (a clear keeps to the depth mask: the birds' and shooting stars' sprites leave it off, and the sky's depth stayed, its far dome nearer by the
     * map's own depth than the map's buildings past some 5 km, which were cut off and came and went as the birds did) */
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
  }
  SEG_END(SEG_SKY);
  set_car_light(&G.rp, &CAR_LIGHT[G.track_city][G.track_zone], &view);
  G.rp.race_wheels = !G.menu.hd_wheels; /* (GRAPHICS > RACE WHEELS) */
  render_begin(&G.rp);
  for (int pass = 0; pass < WPK_PASSES; ++pass) {
    render_blend_pass(pass == WPK_BLEND);
    wpk_draw(G.fr_custom_map ? &G.fr_track : &G.track, &vp, &ident, c->cam_pos, pass, &G.rp);
    if (!G.fr_custom_map) {
      if (G.track_city == CAR_HAKONE) { /* (Hakone's boards: their chevrons' chase, hk_arrow_uv) */
        float u, v;
        hk_arrow_uv(G.rp.time, &u, &v);
        G.rp.uv_shift[0] = u, G.rp.uv_shift[1] = v;
      }
      wpk_draw(&G.arrows[G.track_zone], &vp, &ident, c->cam_pos, pass, &G.rp);
      G.rp.uv_shift[0] = G.rp.uv_shift[1] = 0;
    }
    draw_race_cars(c, &vp, c->cam_pos, pass, movie, CAM_CHASE() || movie, G.phone ? PHONE_TRAFFIC_FAR : 0.0f, &G.rp);
    if (pass == WPK_CUTOUT) draw_shadows(&vp, &car_m);
    SEG_END(SEG_OPAQUE + pass);
  }
  /* the cars' tyre marks (clTireTrackManager), then the headlights' pools on the road
   * (clCarSpotLight), then the street lights' and building lights' glows, and the rows of
   * lights at the goal and the next checkpoint */
  if (!movie && !getenv("WMMT_NO_TRACKS")) spark_draw_tracks(&proj, &view, &G.rp);
  if (!movie && !getenv("WMMT_NO_SMOKE")) spark_draw_smoke(&proj, &view, &G.rp);
  const car_lab_cfg *lab_l = car_lab_get();
  float lp_own_s = (!movie && lab_l->active) ? lab_l->car_scale : 1.0f;
  float lp_oth_s = (!movie && lab_l->active) ? lab_l->traffic_scale : 1.0f;
  {
    float spot_buf[1 + CAR_RIVALS][16];
    const float *spot[1 + CAR_RIVALS];
    int n = 0;
    /* (the roof view too: the player's car is not drawn there, its lamps' pools still are) */
    /* (clCarEffectManager::update 0x85faa57: in the story the player's own pool shows only in
     * the odd periods, the races; not in the realtime movies before them, where the stopped
     * cars' pools lay bands of light out from their doors) */
    if (c->spot && !movie && !run_is(G.race_model)) { /* (a character has no headlights) */
      lab_scale_body(c->body, lp_own_s, spot_buf[n]);
      spot[n] = spot_buf[n];
      n++;
    }
    for (int i = 0; i < CAR_RIVALS; ++i)
      if (c->rival_shown[i] && c->rival_spot[i] && (movie ? G.movie_model[i] : G.rival_model[i]) && !run_is(G.rival_model[i])) {
        lab_scale_body(c->rival_body[i], lp_oth_s, spot_buf[n]);
        spot[n] = spot_buf[n];
        n++;
      }
    if (!getenv("WMMT_NO_SPOT")) lights_draw_spots(&proj, &view, spot, n, G.track_zone == 1, &G.rp);
  }
  /* the headlights' flares (clCarLampHalo, visible with SInfoCarDisp +0x146 as the pools: the movies' cars always, so the
   * story's cut scenes show them though the player's own pool is left out): what a camera in front of a car sees */
  if (!getenv("WMMT_NO_HALO")) {
    if ((CAM_CHASE() || movie) && (movie || (c->spot && !run_is(G.race_model)))) {
      float hb[16];
      lab_scale_body(c->body, lp_own_s, hb);
      lights_draw_halos(&proj, &view, hb, G.race_pack, G.aero_set, &G.rp);
    }
    for (int i = 0; i < CAR_RIVALS; ++i)
      if (c->rival_shown[i] && (movie || (c->rival_spot[i] && !run_is(G.rival_model[i]))) && (movie ? G.movie_model[i] : G.rival_model[i]) && (movie || i < G.n_rival)) {
        float hb[16];
        lab_scale_body(c->rival_body[i], lp_oth_s, hb);
        lights_draw_halos(&proj, &view, hb, movie ? G.movie_pack[i] : G.rival_pack[i], G.dressed ? G.rival_dress[i].aero : 0, &G.rp);
      }
  }
  if (!movie && G.menu.trail_on && !freecam_replay_active()) { /* the tail lamps' trails: kept in the space of the race's camera (none are made in a replay) */
    const float *own = freecam_own_view();
    if (own) { /* the Free Cam looks at them from somewhere else: back into the world, then as it sees that */
      mat4 back = mat4_identity();
      for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) back.m[4 * i + j] = own[4 * j + i];
        back.m[12 + i] = -(own[4 * i] * own[12] + own[4 * i + 1] * own[13] + own[4 * i + 2] * own[14]);
      }
      const mat4 seen = mat4_mul(vp, back);
      trail_draw(&seen, G.interp_alpha, NULL, &G.rp);
    } else trail_draw(&proj, G.interp_alpha, shaken ? c->cam_shake : NULL, &G.rp);
  }
  /* the car's under neon (clCarDisp::update: clNeon::setPosture with the car's frame at its
   * hubs' mean height) */
  if ((CAM_CHASE() || movie) && G.menu.neon[G.menu.maker][menu_slot(&G.menu)]) {
    mat4 f = car_m;
    float hub = 0.25f * (c->tyre[0][13] + c->tyre[1][13] + c->tyre[2][13] + c->tyre[3][13]);
    for (int j = 0; j < 3; ++j) f.m[12 + j] += hub * f.m[4 + j];
    if (lp_own_s != 1.0f) lab_scale_mat(&f, lp_own_s);
    lights_draw_neon(&proj, &view, f.m, G.race_pack, G.menu.aero[G.menu.maker][menu_slot(&G.menu)], G.menu.neon[G.menu.maker][menu_slot(&G.menu)], &G.rp);
  }
  /* a versus' other cars' */
  for (int i = 0; !movie && G.dressed && i < CAR_RIVALS; ++i) {
    const vs_dress_t *d = &G.rival_dress[i];
    if (!d->neon || !c->rival_shown[i] || !G.rival_model[i]) continue;
    mat4 f;
    memcpy(f.m, c->rival_body[i], sizeof f.m);
    float hub = 0.25f * (c->rival_tyre[i][0][13] + c->rival_tyre[i][1][13] + c->rival_tyre[i][2][13] + c->rival_tyre[i][3][13]);
    for (int j = 0; j < 3; ++j) f.m[12 + j] += hub * f.m[4 + j];
    if (lp_oth_s != 1.0f) lab_scale_mat(&f, lp_oth_s);
    lights_draw_neon(&proj, &view, f.m, G.rival_pack[i], d->aero, d->neon, &G.rp);
  }
  if (!G.fr_custom_map) {
    lights_draw(&proj, &view, G.track_zone == 1, G.rp.time, &G.rp);
    lights_draw_goal(&proj, &view, &c->race, G.rp.time, &G.rp);
    lights_draw_ten_line(&proj, &view, &c->race, G.rp.time, &G.rp);
  }
  if (!movie && !getenv("WMMT_NO_SPARK")) spark_draw(&proj, &view, &G.rp), spark_draw_backfire(&proj, &view, &G.rp);
  if (!G.fr_custom_map) {
    if (!movie) stagefx_draw_fireworks(&proj, &view, G.interp ? G.interp_alpha : 1.0f, &G.rp);
    if (!movie) stagefx_draw_world(&proj, &view, &G.rp);
    if (!movie && (G.vs_race || G.menu.vs.free)) junction_draw(&proj, &view, &G.rp);
  }
  render_blend_pass(0);
  /* the fake bloom (clFlare): the map's flare models blurred and added over the frame, last of the 3D as clGraphicFrame::drawHigh has it */
  if (!G.fr_custom_map && G.menu.glow_on && render_hq_glow()) render_flare(&G.track, &vp, c->cam_pos, &G.rp); /* (GRAPHICS > NEON GLOW, unless the frame rate's steps gave it up) */
  SEG_END(SEG_LIGHTS);
  /* the first race frame draws all it can see; after it, whatever the menus left cold that
   * comes into reach, for WARM_MS a frame */
  int warmed = 0;
  if (!G.race_frames && !G.fr_custom_map) {
    warmed = wpk_prewarm(&G.track, &vp, c->cam_pos, 3000.0f, 1 << 30, &G.rp);
    /* and the traffic's models, before the first car comes into view */
    const float origin[3] = { 0, 0, 0 };
    for (int k = 0; k < CAR_TRAFFIC_MODELS; ++k) warmed += wpk_prewarm(&G.traffic[k], &vp, origin, 1e9f, 1 << 30, &G.rp);
  }
  for (double w0 = now_ms(); G.race_frames && !G.fr_custom_map && now_ms() - w0 < WARM_MS;) {
    int k = wpk_prewarm(&G.track, &vp, c->cam_pos, WARM_MARGIN, 1, &G.rp);
    if (!k) k = wpk_prewarm(&G.arrows[G.track_zone], &vp, c->cam_pos, WARM_MARGIN, 1, &G.rp);
    if (!k) break;
    warmed += k;
  }
  G.race_frames++;
  SEG_END(SEG_WARM);
  if (blurred) render_blur_end();
  SEG_END(SEG_BLUR);
  if (G.bm_shown) {
    float k = (float)G.fb_h / 480.0f, x0 = 0.5f * ((float)G.fb_w - 640.0f * k);
    mat4 px = mat4_ortho(0, (float)G.fb_w, (float)G.fb_h, 0, -1, 1);
    render_backmirror_draw(&px, x0 + BM_X * k, BM_Y * k, BM_W * k, BM_H * k);
  }
  /* the consoles (and the touch controls with them) only while the race runs: yt::CState 1
   * and 2; then the end's sprites go up */
  hud_rival_view(view.m, proj.m);
  if (G.ten_freeze > 0) hud_negate(&G.hud);
  if (movie && G.menu.ending == 2) {
    /* the staff roll; a roll's band: the movie there only, the rest black */
    int band = menu_ending_band(G.menu.ending_t);
    if (band) {
      /* clSubScreen (0x85c9ba4): the staff roll's layers drawn off screen, then only the band
       * of them (0, 288 or 0, 0; 640 x 192: its UVs the band's own) over the movie */
      float k = (float)G.fb_h / 480.0f;
      glEnable(GL_SCISSOR_TEST);
      glScissor(0, band == 1 ? 0 : G.fb_h - (int)(192.0f * k + 0.5f), G.fb_w, (int)(192.0f * k + 0.5f));
    }
    menu_ending_draw(&G.menu);
    if (band) glDisable(GL_SCISSOR_TEST);
  } else if (movie) {
    hud_demo_draw(&G.hud);
    /* its last 20 frames fade out (clRaceThread::race: getFade), the race fades in from it */
    float left = G.movie_len - G.movie_frame;
    if (G.movie_fade && left < MOVIE_FADE) hud_fade(&G.hud, fade_grey(G.movie_fade), 1.0f - left / MOVIE_FADE);
  } else if (freecam_active()) {
#ifndef FURA_LITE
    showcase_draw(c, &G.menu, G.fb_w, G.fb_h);
#endif
    freecam_capture(dt);
    freecam_draw();
  } else if (c->race.state == CAR_RACE_RUN && !c->cinematic) hud_draw(&G.hud, c, &in, G.fps);
  else if (!c->cinematic) menu_finish_warm(G.n_ten ? 3 : G.vs_race || G.gh_race || (G.rival >= 0 && G.menu.game == MENU_GAME_STORY) ? 2 : c->race.state == CAR_RACE_GOAL);
#ifndef FURA_LITE
  if (!freecam_active() && !movie) showcase_draw(c, &G.menu, G.fb_w, G.fb_h);
#endif
  /* a story race's goal (issue 11): the 1.5 s before the result, the screen negated with the win's or the loss's line and its face */
  if (G.goal_hold) hud_story_goal(&G.hud);
  menu_finish_draw(&G.menu);
  if (!movie && G.movie_in > 0) hud_fade(&G.hud, fade_grey(G.movie_fade), (float)G.movie_in / MOVIE_FADE);
  if (G.period_in > 0) hud_fade(&G.hud, fade_grey(G.period_fade), (float)G.period_in / MOVIE_FADE);
  hud_white(&G.hud, ten_white_alpha());
  if (G.vs_closed) vs_closed_draw();
  if (G.vs_left_t) vs_left_draw();
  vs_practice_draw();
  SEG_END(SEG_HUD);
#undef SEG_END
  /* now and then, in a frame that is late anyway (the frame before it took two vsyncs or more, as a GPU behind leaves it),
   * how long the GPU takes over its part (glFinish waits for all of it): is the race short of CPU or of GPU? Only a late
   * frame: Mesa on X11 waits for the vsync inside the render (the first draw to the window, the HUD after render_hq's own
   * target), so there every frame's render looked slow, and the sample's wait cost a refresh every 5 s: the picture held,
   * then jumped two steps (a Linux laptop at a steady 60 fps that stuttered) */
  static int gpu_sampled = -1000, gpu_sample_on = -1;
  if (gpu_sample_on < 0) gpu_sample_on = !getenv("MT3DX_GPU_SAMPLE") || atoi(getenv("MT3DX_GPU_SAMPLE")) != 0; /* (test: MT3DX_GPU_SAMPLE=0, none: its wait makes a second frame late) */
  if (G.perf && gpu_sample_on && !bench_on() && dt > 1.5f / 60.0f && G.race_frames - gpu_sampled >= 300) {
    gpu_sampled = G.race_frames;
    double g0 = now_ms();
    glFinish();
    fprintf(G.perf, "%7.2fs gpu sample: render %.2f ms, then the GPU %.2f ms more; draws %d tris %d kmh %.0f blur %.2f"
            " over %d sharp %d\n", G.race_time, g0 - t1, now_ms() - g0, G.rp.draws, G.rp.triangles, car_kmh(c),
            c->cam_blur, G.over_draws, G.menu.sharp_on && !G.sharp_rest);
  }
  { /* test: MT3DX_INTERP_LOG=n logs n frames' timing and the drawn car's place, from the race's frame 120 (how evenly it moves) */
    static int lg = -1, lg_from = 120;
    if (lg < 0) {
      lg = getenv("MT3DX_INTERP_LOG") ? atoi(getenv("MT3DX_INTERP_LOG")) : 0, lg_from = getenv("MT3DX_INTERP_FROM") ? atoi(getenv("MT3DX_INTERP_FROM")) : 120;
      if (lg > 0) setvbuf(stderr, NULL, _IOFBF, 1 << 16); /* (an unbuffered stderr to a file took 20 ms a line on Windows: the logged race ran at 40 fps and was no test of a fast display) */
    }
    if (lg > 0 && G.race_frames > lg_from && G.race_frames <= lg_from + lg) {
      float eye[3]; /* (the eye the drawn view matrix really has, and how far it is from the drawn car: it must not change between frames) */
      for (int j = 0; j < 3; ++j) eye[j] = -(c->cam_view[4 * j] * c->cam_view[12] + c->cam_view[4 * j + 1] * c->cam_view[13] + c->cam_view[4 * j + 2] * c->cam_view[14]);
      float dx = eye[0] - c->body[12], dy = eye[1] - c->body[13], dz = eye[2] - c->body[14];
      fprintf(stderr, "interp: f %d dt %.2f ms use %.2f steps %d alpha %.3f smooth %d car %.3f %.3f cam %.3f %.3f eyedist %.3f fwdy %.4f rightY %.4f eyedy %.4f eye %.3f %.3f fwd %.5f %.5f\n", G.race_frames, (double)dt * 1e3, (double)G.interp_use * 1e3, steps, (double)G.interp_alpha, G.interp, (double)c->pos[0], (double)c->pos[2], (double)c->cam_pos[0], (double)c->cam_pos[2], (double)sqrtf(dx * dx + dy * dy + dz * dz), (double)c->cam_view[6], (double)c->cam_view[1], (double)dy, (double)eye[0], (double)eye[2], (double)c->cam_view[2], (double)c->cam_view[10]);
    }
  }
  if (getenv("MT3DX_GPUTIME") && G.race_frames % 30 == 0) { /* test: how long the GPU needs for this frame (glFinish), twice a second, with the speed and the radial blur */
    double g0 = now_ms();
    glFinish();
    fprintf(stderr, "gputime: race frame %d cpu %.2f ms, gpu wait %.2f ms, kmh %.0f blur %.2f draws %d tris %d\n", G.race_frames, g0 - t1, now_ms() - g0, car_kmh(c), c->cam_blur, G.rp.draws, G.rp.triangles);
  }
  if (pose_swapped) pose_set(&G.car, &pose_real), pose_swapped = 0, spark_blend(NULL, 1.0f); /* (the real state again) */
  if (G.paused) {
    menu_pause_draw(&G.menu);
    if (G.vs_closed) vs_closed_draw();
  if (G.vs_left_t) vs_left_draw();
    vs_practice_draw();
    return;
  }
  perf_frame(dt, steps, t1 - t0, now_ms() - t1, warmed, &G.rp);
  static int frame;
  /* (glGetError waits for the GPU to catch up: 13 ms of a frame on a PC, every 150 frames, in every test run that has MT3DX_LOG on, play.bat's too: asked for apart, MT3DX_GLERR) */
  /* (this line, with a car_kmh call in it, took 13-17 ms of a frame on a PC every time it was printed: the first 10 frames and then each 150th, in a run with
   * MT3DX_LOG, as play.bat's. It is for the first frames only now) */
  if (getenv("MT3DX_LOG") && frame < 10)
    fprintf(stderr, "frame %d dt %.3f draws %d tris %d car %.1f %.1f %.1f cam %.1f %.1f %.1f traffic %d blur %.3f\n", frame, dt, G.rp.draws, G.rp.triangles, c->pos[0], c->pos[1], c->pos[2],
            c->cam_pos[0], c->cam_pos[1], c->cam_pos[2], c->n_traffic, c->cam_blur);
  frame++;
}

const char *app_save_folder(void) { return G.save_dir; }
const char *app_exports_folder(void) {
  static char p[1100];
  snprintf(p, sizeof p, "%s/exports", G.save_dir);
#ifdef _WIN32
  _mkdir(p);
#else
  mkdir(p, 0755);
#endif
  return p;
}

/* ---- the save data screen's work (menu.h sd_act): src/savedata.h ---- */
static void (*sd_copy_out)(const char *path), (*sd_pick)(const char *dir, int many);
static int sd_picked; /* (1: a name in sd_picked_name) */
static char sd_picked_name[400];
void app_savedata_hooks(void (*copy_out)(const char *path), void (*pick)(const char *dir, int many)) {
  sd_copy_out = copy_out, sd_pick = pick;
  G.menu.sd_phone = pick != NULL;
}
void app_data_import_offer(void) { G.menu.sd_data = 1; }
int app_savedata_picked(const char *name) {
  if (sd_picked) return 0;
  snprintf(sd_picked_name, sizeof sd_picked_name, "%s", name ? name : "");
  return sd_picked = 1;
}
static void (*text_ask)(const char *title, const char *text, int max);
static volatile int text_typed; /* (1: a text in text_buf, 2: cancelled; from the platform's thread) */
static char text_buf[1024];
void app_text_hook(void (*ask)(const char *title, const char *text, int max)) { text_ask = ask; }
int app_text_put(const char *text) { return G.in_menu && !G.paused && menu_mods_put(&G.menu, text); }
void app_text_typed(const char *text) {
  snprintf(text_buf, sizeof text_buf, "%s", text ? text : "");
  text_typed = text ? 1 : 2;
}
/* MODS' files (src/modmenu.h): the kinds it wants a file of, once, for the desktop's dialog; what was chosen, or why nothing can be; one dropped on the
 * window. The phone's picker copies its file into the mods folder's incoming first (app_savedata_picked), a song into a folder there with its pack's name */
const char *app_file_pick(const char **pack) {
  *pack = NULL;
  const char *kinds = G.in_menu ? menu_mods_pick(pack) : NULL;
  if (!kinds || !sd_pick) return kinds;
  char dir[1300];
  snprintf(dir, sizeof dir, "%s/incoming%s%s", s3_dir(), *pack ? "/" : "", *pack ? *pack : "");
  s3_mkdirs(dir);
  sd_pick(dir, *pack != NULL);
  return NULL;
}
void app_file_list(int on) { menu_mods_file_list(on); }
void app_file_song(const char *pack, const char *path) { menu_mods_add(&G.menu, pack, path); }
void app_file_picked(const char *path, const char *error) { menu_mods_file(&G.menu, path, error); }
void app_file_dropped(const char *path) {
  if (G.in_menu && !G.paused) menu_mods_drop(&G.menu, path);
}
static void mods_frame(void) {
  const char *title, *text, *pack;
  if (sd_pick) app_file_pick(&pack);
  const int most = text_ask && G.in_menu ? menu_mods_ask(&title, &text) : 0;
  if (most) text_typed = 0, text_ask(title, text, most);
  if (text_typed) menu_mods_typed(&G.menu, text_typed == 1 ? text_buf : NULL), text_typed = 0;
  char said[300];
  const int song = music_convert(said, sizeof said);
  if (song) menu_mods_song(&G.menu, song < 0, said);
  const char *out = menu_mods_out();
  if (out && sd_copy_out) sd_copy_out(out);
  char path[1500], *file = strchr(sd_picked_name, '/');
  if (!sd_picked || (file ? !G.in_menu : !menu_mods_on(&G.menu))) return;
  sd_picked = 0;
  if (!sd_picked_name[0]) return;
  snprintf(path, sizeof path, "%s/incoming/%s", s3_dir(), sd_picked_name);
  if (file && strcmp(file, "/?")) { /* (a song, whatever the player does meanwhile) */
    *file = 0, app_file_song(sd_picked_name, path), remove(path);
    return;
  }
  if (file) sd_picked_name[0] = '?';
  if (sd_picked_name[0] == '?') app_file_picked(NULL, "THAT FILE COULD NOT BE COPIED");
  else app_file_picked(path, NULL), remove(path);
}
static void sd_caps(char *d, size_t n, const char *s) {
  snprintf(d, n, "%s", s);
  for (char *c = d; *c; ++c) *c = (char)toupper((unsigned char)*c);
}
static void sd_fill_list(menu_state *m) {
  savedata_file f[SAVEDATA_LIST];
  m->sd_n = savedata_list(G.save_dir, f);
  for (int i = 0; i < m->sd_n; ++i) {
    snprintf(m->sd_file[i], sizeof m->sd_file[i], "%s", f[i].name);
    sd_caps(m->sd_name[i], sizeof m->sd_name[i], f[i].name);
    char *ext = strstr(m->sd_name[i], ".S3DXSAVE");
    if (ext && !ext[9]) *ext = 0; /* (shown without its ending: the long names clear the button) */
    const time_t t = (time_t)f[i].when;
    struct tm tm = *localtime(&t);
    if (f[i].files < 0) snprintf(m->sd_info[i], sizeof m->sd_info[i], "DAMAGED OR NOT A SAVE FILE: IT CANNOT BE IMPORTED");
    else snprintf(m->sd_info[i], sizeof m->sd_info[i], "%d FILES, %ld KB, MADE %04d-%02d-%02d %02d:%02d", f[i].files, (f[i].bytes + 1023) / 1024, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
  }
}
static void savedata_frame(void) {
  menu_state *m = &G.menu;
  mods_frame();
  m->sd_folder = m->fw_row; /* (Windows: its folder opened by the shell) */
  if (sd_picked) { /* (the platform's file picker: the file is in the exports folder now) */
    sd_picked = 0;
    if (m->screen == MENU_SAVEDATA && m->sd_mode == MENU_SD_PICK) {
      sd_fill_list(m);
      for (int i = 0; i < m->sd_n; ++i)
        if (sd_picked_name[0] && !strcmp(m->sd_file[i], sd_picked_name)) m->sd_pick = i, m->sd_mode = MENU_SD_SURE, m->sd_row = 1;
      if (sd_picked_name[0] && m->sd_mode != MENU_SD_SURE) snprintf(m->sd_msg[0], sizeof m->sd_msg[0], "THAT FILE COULD NOT BE COPIED");
    }
  }
  const int act = m->sd_act;
  if (!act || m->screen != MENU_SAVEDATA) {
    m->sd_act = 0;
    return;
  }
  m->sd_act = 0;
  char name[96], why[64];
  m->sd_msg[0][0] = m->sd_msg[1][0] = 0;
  if (act == MENU_SD_ACT_EXPORT) {
    if (savedata_export(G.save_dir, "super3dx-save", name, sizeof name, why, sizeof why) == 0) {
      char shown[96];
      sd_caps(shown, sizeof shown, name);
      snprintf(m->sd_msg[0], sizeof m->sd_msg[0], "EXPORTED: %s", shown);
      snprintf(m->sd_msg[1], sizeof m->sd_msg[1], "%s", sd_copy_out ? "A COPY IS IN DOWNLOADS/FURA3DXPLUS." : "IT IS IN THE EXPORTS FOLDER, IN THE SAVE FOLDER.");
      if (sd_copy_out) {
        char path[1400];
        snprintf(path, sizeof path, "%s/exports/%s", G.save_dir, name);
        sd_copy_out(path);
      }
      snd_menu(SND_START);
    } else
      snprintf(m->sd_msg[0], sizeof m->sd_msg[0], "%s", why);
  } else if (act == MENU_SD_ACT_LIST) {
    sd_fill_list(m);
    if (!m->sd_n) {
      snprintf(m->sd_msg[0], sizeof m->sd_msg[0], "NO EXPORTED FILES FOUND.");
      snprintf(m->sd_msg[1], sizeof m->sd_msg[1], "%s", sd_pick ? "PICK ANOTHER FILE TO CHOOSE ONE FROM THIS DEVICE." : "PUT A .S3DXSAVE FILE IN THE SAVE FOLDER'S EXPORTS FOLDER.");
    }
  } else if (act == MENU_SD_ACT_PHONE_PICK) {
    if (sd_pick) sd_pick(app_exports_folder(), 0);
  } else if (act == MENU_SD_ACT_FOLDER) {
    app_exports_folder();
    m->net_act = 7; /* (the platform opens it) */
  } else if (act == MENU_SD_ACT_IMPORT) {
    if (m->sd_pick < 0 || m->sd_pick >= m->sd_n) return;
    if (savedata_stage(G.save_dir, m->sd_file[m->sd_pick], why, sizeof why) == 0) {
      m->sd_mode = MENU_SD_DONE, m->sd_row = 0;
      snprintf(m->sd_msg[0], sizeof m->sd_msg[0], "READY. YOUR SAVE AS IT WAS IS EXPORTED AS BEFORE-IMPORT.");
      snprintf(m->sd_msg[1], sizeof m->sd_msg[1], "NOTHING YOU DO BEFORE THE RESTART IS KEPT.");
      snd_menu(SND_START);
    } else {
      m->sd_mode = MENU_SD_PICK, m->sd_row = m->sd_pick;
      snprintf(m->sd_msg[0], sizeof m->sd_msg[0], "%s", why);
    }
  } else if (act == MENU_SD_ACT_DATA) {
    char path[1200];
    snprintf(path, sizeof path, "%s/" SAVEDATA_ASK_DATA, G.save_dir);
    FILE *f = fopen(path, "w");
    if (f && fclose(f) == 0) G.sd_exit = 1;
    else snprintf(m->sd_msg[0], sizeof m->sd_msg[0], "THE SAVE FOLDER CANNOT BE WRITTEN");
  } else if (act == MENU_SD_ACT_RESTART)
    G.sd_exit = 1;
}
/* the game closing: the versus off, and the server address typed or saved for the next time forgotten (a room code or an address that stays in the field) */
void app_vs_leave(void) {
  vs_off();
  nat_quit();
  char path[1200];
  snprintf(path, sizeof path, "%s/vs_server", G.save_dir);
  remove(path);
  G.menu.vs.ip[0] = 0;
}

/* the quit key's two presses (issue 101): when the first came, and the key's name for the notice */
#define QUIT_WINDOW_MS 2000.0
static volatile double quit_first;
static char quit_key[16];

int app_quit_request(const char *key) {
  const double t = now_ms(), f = quit_first;
  if (f > 0.0 && t - f < QUIT_WINDOW_MS) {
    quit_first = 0.0;
    fprintf(stderr, "quit: confirmed\n");
    return 1;
  }
  snprintf(quit_key, sizeof quit_key, "%s", key && *key ? key : "ESC");
  quit_first = t;
  return 0;
}

/* the notice across the middle of the screen, over the menus and the race alike, faded out over its last quarter second */
static void quit_draw(void) {
  const double f = quit_first, age = f > 0.0 ? now_ms() - f : QUIT_WINDOW_MS;
  if (age >= QUIT_WINDOW_MS) return;
  char s[48];
  snprintf(s, sizeof s, "PRESS %s AGAIN TO QUIT", quit_key);
  const float w = G.hud.screen_w, h = G.hud.screen_h, px = 4.0f, tw = hud_ui_text_width(s, px);
  const float a = age > QUIT_WINDOW_MS - 250.0 ? (float)((QUIT_WINDOW_MS - age) / 250.0) : 1.0f;
  glViewport(0, 0, G.fb_w, G.fb_h);
  hud_ui_begin(w, h);
  hud_ui_rect(0, 0.5f * h - 60.0f, w, 120.0f, 0, 0, 0, 0.7f * a);
  hud_ui_text(s, 0.5f * (w - tw), 0.5f * h - 3.5f * px, px, 1.0f, 1.0f, 1.0f, a);
  hud_ui_end();
}

#ifndef FURA_LITE
/* OPTION > BACK UP SAVE: what SAVE DATA exports (savedata.c) copied to backups/YYYYMMDD-HHMMSS, the 5 newest kept. */
static void backup_mkdir(const char *d) {
#ifdef _WIN32
  _mkdir(d);
#else
  mkdir(d, 0755);
#endif
}

static int backup_name_ok(const char *s) { /* YYYYMMDD-HHMMSS: the folders this made, the only ones it ever deletes */
  if (strlen(s) != 15 || s[8] != '-') return 0;
  for (int i = 0; i < 15; ++i)
    if (i != 8 && (s[i] < '0' || s[i] > '9')) return 0;
  return 1;
}

static void backup_rm(const char *root, const char *name) {
  char d[1300], f[1400];
  const char *sub[3] = { "", "/records", "/ghosts" };
  for (int k = 2; k >= 0; --k) {
    snprintf(d, sizeof d, "%s/%s%s", root, name, sub[k]);
    DIR *dd = opendir(d);
    if (dd) {
      struct dirent *e;
      while ((e = readdir(dd))) {
        if (e->d_name[0] == '.') continue;
        snprintf(f, sizeof f, "%s/%s", d, e->d_name);
        remove(f); /* (a file; a folder in it stays and keeps its parent) */
      }
      closedir(dd);
    }
    rmdir(d);
  }
}

static void backup_save(void) {
  char root[1200], dir[1300], ts[24], msg[64];
  time_t t = time(NULL);
  strftime(ts, sizeof ts, "%Y%m%d-%H%M%S", localtime(&t));
  snprintf(root, sizeof root, "%s/backups", G.save_dir);
  snprintf(dir, sizeof dir, "%s/%s", root, ts);
  backup_mkdir(root), backup_mkdir(dir);
  int n = 0, ok = savedata_copy(G.save_dir, dir, &n) == 0;
  char names[64][16];
  int cnt = 0;
  DIR *d = opendir(root);
  if (d) {
    struct dirent *e;
    while ((e = readdir(d)) && cnt < 64)
      if (backup_name_ok(e->d_name)) snprintf(names[cnt++], 16, "%s", e->d_name);
    closedir(d);
  }
  for (int i = 1; i < cnt; ++i) /* (oldest first) */
    for (int j = i; j > 0 && strcmp(names[j - 1], names[j]) > 0; --j) {
      char tmp[16];
      memcpy(tmp, names[j], 16), memcpy(names[j], names[j - 1], 16), memcpy(names[j - 1], tmp, 16);
    }
  for (int i = 0; i < cnt - 5; ++i) backup_rm(root, names[i]);
  if (n == 0) snprintf(msg, sizeof msg, "BACKUP FAILED");
  else snprintf(msg, sizeof msg, ok ? "SAVE BACKED UP: %s" : "BACKUP INCOMPLETE: %s", ts);
  cam_toast_text(msg);
  fprintf(stderr, "backup: %d files to %s (%s)\n", n, dir, ok ? "ok" : "some failed");
}
#endif

/* The menus by the steering wheel and its pedals (issue 88; the arcade's clMenuInput::exec): turned past a third of its lock the wheel moves the selection that
 * way, once, with a knock (ffb_menu_hit), and has to come back past that point before it moves that way again. (The arcade goes on moving while the wheel is held
 * over, after 1.2 s; here it does not.) The gas is OK and the brake BACK, past 0.7 of their throw as there. Only for a steering wheel's own axes (bind.h, AXIS_W0 on):
 * a pad's stick has its own way. Not on the KEY BINDINGS screen, where the wheel and the pedals are tried and bound. */
#define WM_POINT (1.0f / 3.0f)
#define WM_BACK (WM_POINT - 0.03f) /* (a little inside it, so a wheel resting on the point does not chatter) */
#define WM_PEDAL 0.7f

static float wm_value(int action) {
  const bind_axis *a = bind_axis_get(action);
  return a->axis >= AXIS_W0 ? bind_axis_value(action, G.menu.axis_raw) : 0.0f; /* (not the race's copy, which a pause clears) */
}

static void wheel_menu(float dt) {
  static int ctx_was, side, held[2] = { 1, 1 };
  static float wait;
  enum { OFF, TITLE, MENUS, PAUSE, RESULT };
  const int ctx = G.in_menu ? (G.menu.screen == MENU_BINDINGS ? OFF : G.menu.screen < MENU_START ? TITLE : MENUS) : G.paused ? PAUSE : G.menu.finish ? RESULT : OFF;
  const bind_axis *st = bind_axis_get(BA_STEER);
  const int steers = st->axis >= AXIS_W0 && (ctx == MENUS || ctx == PAUSE);
  ffb_menu(steers, dt);
  /* the wheel's angle: the share of its lock, or what the race makes of it (the sensitivity) if that is more */
  float v = wm_value(BA_STEER);
  if (st->axis >= AXIS_W0) {
    const float raw = G.menu.axis_raw[st->axis] * (st->invert ? -1.0f : 1.0f);
    if (fabsf(raw) > fabsf(v)) v = raw;
  }
  if (ctx != ctx_was) { /* what is turned or pressed already does nothing here until it comes back (the race's gas at the goal, the wheel at the pause) */
    ctx_was = ctx;
    side = v >= WM_POINT ? 1 : v <= -WM_POINT ? -1 : 0;
    held[0] = held[1] = 1;
    wait = ctx == RESULT ? 1.0f : 0.25f;
  }
  if (wait > 0.0f) wait -= dt;
  if (ctx == OFF) return;
  const int now = v >= WM_POINT ? 1 : v <= -WM_POINT ? -1 : fabsf(v) < WM_BACK ? 0 : v * (float)side > 0.0f ? side : 0;
  if (now != side) {
    side = now;
    if (side && steers) {
      if (getenv("MT3DX_LOG")) fprintf(stderr, "wheel menu: %s at %.2f\n", side > 0 ? "right" : "left", (double)v);
      app_menu_action(side > 0 ? BM_RIGHT : BM_LEFT);
      ffb_menu_hit();
    }
  }
  for (int p = 0; p < 2; ++p) {
    const float pv = wm_value(p ? BA_BRAKE : BA_GAS);
    if (held[p]) {
      if (pv < WM_PEDAL - 0.3f && wait <= 0.0f) held[p] = 0;
    } else if (pv > WM_PEDAL) {
      held[p] = 1;
      if (p && (ctx == TITLE || ctx == RESULT)) continue;
      if (getenv("MT3DX_LOG")) fprintf(stderr, "wheel menu: %s\n", p ? "brake, BACK" : "gas, OK");
      app_menu_action(p ? BM_BACK : BM_OK);
    }
  }
}

void app_frame(float dt) {
  pad_gone_pause();
  wheel_menu(dt);
#ifdef FURA_LITE
  app_frame_body(dt);
#else
  bench_tick();
  tr_tick(dt);
  const int look = bench_look();
  app_frame_body(dt);
  bench_looked(look);
  if (G.menu.backup_req) G.menu.backup_req = 0, backup_save();
#endif
  cam_toast_draw();
#ifndef FURA_LITE
  bench_draw_overlay();
  tr_draw();
#endif
  if (app_movie() < 0) quit_draw(); /* (under an attract movie the platform draws it after the movie: app_quit_overlay) */
}

void app_quit_overlay(void) { quit_draw(); }

int app_back_key(const char *key) {
  if (bench_stop() || tr_act(MENU_ACT_BACK)) return 0;
  if (freecam_input()) { /* the phone's back: out of the Free Cam */
    freecam_request_exit();
    return 0;
  }
  if (G.local_phase == 4 && !G.local_paused) { /* Local Multi / NPC Versus race: open pause menu */
    local_pause_open(0);
    return 0;
  }
  if (G.local_phase >= 1 && G.local_phase <= 3) { /* (the seat 1P works) */
    menu_action(&G.local_menu[local_pick_seat()], MENU_ACT_BACK);
    return 0;
  }
  if (G.local_phase != 0) {
    if (G.local_phase != 6) app_menu_action(BM_BACK);
    return 0;
  }
  if (G.in_menu && G.menu.screen <= MENU_START) return app_quit_request(key) ? 1 : 2; /* (the title and its attract loop: the starting page) */
  if (app_racing()) { /* (a race: its pause, where back goes on as the menus' BACK) */
    app_key(APP_KEY_PAUSE, 1);
    app_key(APP_KEY_PAUSE, 0);
    return 0;
  }
  app_menu_action(BM_BACK);
  return 0;
}
