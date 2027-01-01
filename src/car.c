/* The race on the arcade's own code: CSeq::Init and CSeq::Exec, the arcade's race
 * sequence (the player's car, the traffic and what they hit), recompiled to C
 * (src/phys/phys_rc.c). This file sets the race up and reads back what to draw. */
#include "car.h"
#ifndef FURA_LITE
#include "showcase.h"
#endif
#include "collide.h"
#include "cmapphys.h"
#include "netdiag.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "phys/rc_runtime.h"

static void read_body(car_state *c);
void f_89878c4(void); /* yt::CSeq::Init(SConfigPlay const&) */
void f_8983f64(void); /* yt::CSeq::Exec(std::auto_ptr<clGameInput> const&) */
void f_89a2584(void); /* yt::CElapse::Init */
void f_89a2548(void); /* yt::CElapse::SetByMul */
void f_89825a8(void); /* yt::CSeq::GetInfoOtherCarDisp */
void f_8982630(void); /* yt::CSeq::GetInfoOnComerDisp(int, SInfoOnComerDisp*) */
void f_89b45d0(void); /* yt::CMachine::GetInfoCarDisp */
void f_89b410c(void); /* yt::CMachine::GetInfoCarEffect */
void f_89ce5a4(void); /* yt::CTire::GetForce(yt::STireInput const&) const, for car_phys */
#ifdef WMMT_EGL
#include <stdlib.h>
void f_89bcca8(void); /* yt::CMcPilot::Drive, for the desktop harness's WMMT_PILOT */
#endif
void f_89ba620(void); /* yt::CMachine::GetInfoCarCamera */
void f_8982580(void); /* yt::CSeq::GetInfoMirrorCamera */
void f_8982338(void); /* yt::CSeq::GetInfoCarCamera */
void f_89c4000(void); /* yt::CAreaProcessorBase::GetInfoJctBlockDisp */
void f_89c50c0(void); /* yt::CSlit::GetFirstPoint(float, float) const */
void f_89ba05c(void); /* yt::CMachine::SetFirstPos(SFirstPoint const&, float) */
void f_8983950(void); /* yt::CSeq::Get2DInfoRace */
void f_8983874(void); /* yt::CSeq::Get2DInfoMap */
void f_898380c(void); /* yt::CSeq::Get2DInfoSign */
void f_8982f4c(void); /* yt::CSeq::Get2DInfoJctSelect */
void f_8983cd8(void); /* yt::CSeq::GetInfoJctDecideLine */
void f_898f518(void); /* yt::CSeq::GetInfoGoalLine */
void f_898f6d4(void); /* yt::CSeq::GetInfoSplitLine */
void f_8983e5c(void); /* yt::CSeq::GetInfoTenRivalLine */
void f_8983488(void); /* yt::CSeq::GetInfoRivalCarDisp */
void f_898287c(void); /* yt::CSeq::Get2DInfoStory */
void f_898317c(void); /* yt::CSeq::GetPlayResult */
void f_898332c(void); /* yt::CSeq::GetPlayLog(youTitle::_TitleRunningLog_ *) */
void f_858d8e8(void); /* youTitle::GetTitleList(_TitleData_ &, _TITLEDATALIST_ &) */
void f_899b378(void); /* yt::CConfigLoader::GetStorySeries(file, int, ESeries), returning SStorySeries */
void f_8982be8(void); /* yt::CSeq::Get2DInfoTenFight(S2DInfoTenFight *) */
void f_89923e4(void); /* yt::GetTenFightRaceField(EStage, level), returning SConfigRaceField */
/* YOURTMOVIE_CPP::clMovieSystem, the realtime movies (clRaceThread::initStory, race) */
void f_85b15a8(void); /* Cut::clCutIn::clCutIn() */
void f_8986878(void); /* yt::CSeq::End() */
void f_85b16a4(void); /* Cut::clCutIn::Init(int, int) */
void f_85b3754(void); /* Cut::clCutIn::Update() */
void f_89fe784(void); /* clMovieSystem::clMovieSystem(unsigned int) */
void f_89fd9d0(void); /* clMovieSystem::Init(eMovieType, ECarType x4), returning the movie's length in frames */
void f_89fe890(void); /* clMovieSystem::UpDate(float frame) */
void f_89fde9c(void); /* clMovieSystem::GetRTMovieCamera(SInfoCarCamera *) */
void f_89924c8(void); /* yt::GetTargetRaceField(ERamp, float route, bool tutorial): a SConfigRaceField */
void f_8982d44(void); /* yt::CSeq::Get2DInfoTarget(S2DInfoTarget *) */
void f_89e1320(void); /* yt::CSampler::SetAreaPtAry: the areas its samples go through */
void f_89e61dc(void); /* yt::CSampler::Save */
void f_89e12d4(void); /* yt::CSampler::SetFileName(const char *) */
void f_89e66ec(void); /* yt::SSampleInfo070426::Reset() */
void f_89e1130(void); /* yt::CSampler::SamplingConfig(float, int, int) */
void f_89e03e0(void); /* yt::CSampler::SamplingStart(EStage, int) */
void f_89fdfe8(void); /* clMovieSystem::GetRTMovieCarDisp(int, SInfoCarDisp *) */

/* arcade enums and data */
#define TRANS_AT 0u
#define TRANS_MT 1u
#define MODE_STORY 4u            /* EGameMode (GetEGameModeName) */
#define MODE_TIME_ATTACK 6u
/* SConfigPlay, what clRaceThread hands CSeq::Init */
#define CFG_CAR 0x00u
#define CFG_POWER 0x08u
#define CFG_HANDLING 0x0cu
#define CFG_TRANS 0x10u
#define CFG_STAGE 0x1cu
#define CFG_AREA 0x24u
#define CFG_DIST 0x28u
#define CFG_GOAL 0x2cu           /* the goal's odometer reading (SRaceField +0x10) */
#define CFG_MODE 0x34u
#define CFG_CARD 0x19u           /* a byte: the player has a card (clV386CardData::hasCard) */
#define CFG_LEVEL 0x38u          /* the story's loop (initStory: clWorkSpace +0x20, "lap") */
#define CFG_LOSSES 0x3cu         /* the episode's losses (clWorkSpace +0x24), easing the rivals */
#define CFG_RIVALS 0x44u         /* how many rivals (up to 3), then their ECharacter and ECarType */
#define CFG_RIVAL_CHAR 0x48u
#define CFG_RIVAL_CAR 0x54u
#define CFG_SERIES 0x40u         /* the story's ESeries (CSeq::Init: CConfigLoader::GetStorySeries) */
#define STORY_CONFIG RCA(9433da8)  /* "data/carconfig/ytConfigStory.txt" */
#define RACE_FIELD 0x1cu         /* SConfigRaceField, 6 words: CFG_STAGE .. the goal and on */
#define CFG_TA_TRAFFIC 0xacu     /* clWorkSpace::isTaOtherCar: time attack with the traffic on */
#define CFG_TEN_LEVEL 0xb8u      /* the 10-in-a-row's level (clRaceThread::initTen: 10 = extend) */
#define MODE_TEN_FIGHT 7u        /* EGameMode of the 10-in-a-row */
#define MODE_TARGET 8u           /* EGameMode of the ghost battle (clRaceThread::initTarget); its ghost's part of SConfigPlay: */
#define CFG_TG_CAR 0xbcu         /* ECarType, then the power, the handling, the hours it has held the crown */
#define CFG_TG_POWER 0xc0u
#define CFG_TG_HANDLING 0xc4u
#define CFG_TG_HOURS 0xc8u
#define CFG_TG_RUN 0xccu         /* const char *: its recorded run's file (0: none, the CPU drives it) */
#define CFG_TG_CROWN 0xd0u       /* a byte */
#define CFG_TG_TUTORIAL 0xd1u    /* a byte */
#define CFG_TG_RECORD 0x118u     /* a byte: the player's run is recorded */
#define CFG_TG_RECORD_TO 0x11cu  /* const char *: the file it is saved to */
/* CSeq's globals */
#define SAMPLER_PTR RCA(9802880)   /* yt::CSampler *: the player's recorder */
#define MACHINE_PTR RCA(98028e4)   /* CMachine */
#define OTHER_GEN_PTR RCA(9802894) /* COtherGen, the traffic */
#define LX_RIVALS RCA(980289c)     /* yt::CLxRival *[3]: a versus' link cars (rivals 1..3) */
#define COUNTDOWN RCA(9802a68)     /* CState: seconds of countdown left (Prep_CountDown sets 4) */
#define TIME_KEEPER_PTR RCA(98028c8) /* CTimeKeeper, the checkpoints (the first is the start, the last the goal) */
#define TK_COUNT 0x00u           /* checkpoints */
#define TK_ODO 0x04u             /* float[]: the odometer reading of each (the last is the goal) */
#define TK_EXTEND 0x08u          /* float[]: seconds each one gives */
#define TK_SPLIT 0x10u           /* float[]: seconds since the start when each was passed */
#define TK_NEXT 0x14u            /* the next one to pass */
#define PLAY_VIEW RCA(9802820)     /* CSeq's EPlayView (CSeq::GetInfoCarCamera hands it CMachine's) */
#define STATE RCA(9802a78)         /* CState::GetStateName: 2 Run, 4 SlowDown, 5 StopWait, 6 TimeUp, 7 GoalWait, 8 Goal */
/* CSeq::Init gets the STireDimension from the display model here: a hook hands it the spec's */
#define TIRE_HOOK RCA(898aa8d)
#define TIRE_FRAME 0xd4u         /* the STireDimension at ebp - 0xd4 */
#define TEN_TIRE_HOOK RCA(8985a4a)   /* CSeq::Exec's next 10-in-a-row rival: CRivalSetting::GetSettingPt's 4th argument */
#define CUTIN_ON RCA(9802970)      /* yt::CSeq::GetCutInInfoPt: the info at *CUTIN_INFO while set */
#define CUTIN_INFO RCA(9802860)
#define TEN_RIVAL_NO RCA(9802acc)    /* CTenSeq: the rival on the road now, 0 the first */
#define RIVAL_TIRE_HOOK RCA(898e699) /* and CRivalSetting::GetSettingPt the rival's, its 6th argument */
#define TARGET_TIRE_HOOK RCA(898807e) /* CSeq::Init, before TIRE_HOOK: CTargetSetting::GetSettingPt, a ghost's with its run, at [esp + 8] */
#define GHOST_TIRE_HOOK RCA(898f18d) /* and CRivalSetting::GetSettingPt a ghost's without a run, at [esp + 0x10] */
#define COMPENSATE_HOOK RCA(8984557) /* CSeq::Exec right after CLinx::Compensate */
/* CMachine fields */
#define M_SPEED 0x77cu            /* its speed as the automatic gearbox reads it, mm/s */
#define M_ENGINE 0x2c4u          /* CTransmission (engine state at +8: rad/s, AT flag at +0x34, gear at +0x3c) */
#define M_TURBO 0x340u           /* CTurbo (boost at +4) */
#define M_AREA_PROC 0x938u       /* CAreaProcessorBase*, followed by its SAreaProcessorInfo */
#define JCT_BLOCK_NAMES RCA(93d9d00) /* const char* by junction block id (clCourseArrow) */
#define TA_LENGTHS RCA(9778900)    /* GetTimeAttackRaceField: by EStage from 363, {u32 start, f32 length in mm} */
#define TA_STAGE0 363u

/* The time attack courses by course card, with the start each one gets from
 * GetConfigRaceField_TimeAttack(EStage): area and distance; and the arcade's course id
 * (nsMenuCheck::taCourseIDFromMenuOrder of the card's place: ids 5, 7 and 11 have no card). */
/* (len: the course's length in mm where it is not its stage's in TA_LENGTHS, 0 the arcade's; slot1: its ranking slot + 1 where it is not its
 * stage's, stage - 363, 0 the arcade's) */
static const struct { uint32_t stage, area; float dist; int id; float len; int slot1; } COURSES[CAR_COURSES] = {
  { 363, 28, 1535000.0f, 0 },   /* TA_C1In: TkC1_In */
  { 364, 36, 2930000.0f, 1 },   /* TA_C1Out: TkGinza_Down */
  { 365, 44, 1095000.0f, 2 },   /* TA_RingLeft: TkN9_In */
  { 366, 37, 670000.0f, 3 },    /* TA_RingRight: TkGinza_Up */
  { 367, 45, 7220000.0f, 4 },   /* TA_WanganEast: TkN9_Out */
  { 369, 13, 1185000.0f, 6 },   /* TA_K1_Down: KgK1_Out */
  { 376, 64, 150000.0f, 8 },    /* NAGOYA: NkNagoya */
  { 371, 5, 5000.0f, 9 },       /* OSAKA: OsTonbori */
  { 377, 72, 11870000.0f, 14 }, /* FUKUOKA: FkFukuoka */
  { 372, 59, 390000.0f, 10 },   /* HAKONE_OUTWARD: HkHakone */
  { 374, 55, 3630000.0f, 12 },  /* SYUTOKO_TOKYO: TkTennouzu_Up */
  { 375, 56, 815000.0f, 13 },   /* SYUTOKO_KANAGAWA: TkTokyokou_Down */
  /* the courses this arcade gave no card (issue 73): yt::GetTimeAttackRaceField's own starts and lengths (0x9789900 by stage, the ramps at
   * 0x944bfc4). Their enum names say the other way round, but their starts and the old cards' names (menu_p_course_name_05, 07, 10), the
   * pre-race names (menu_p_pre_course_s05, s08, s10) and routes (cs_sk_wg_e, cs_sk_yh_d) say: */
  { 368, 18, 2560000.0f, 5 },   /* TA_WanganWest: Wangan line (eastbound), from Daikoku */
  { 370, 54, 1450000.0f, 7 },   /* TA_K1_Up: Yokohane line Downward, from Shibaura */
  /* HAKONE_HOMEWARD: Hakone Inbound, the arcade's own: Hakone's usual start (ramp 25, HkBack) to the top, one way (8.3 km) */
  { 373, 59, 390000.0f, 11 },
  /* Hakone Outbound, the port's (the arcade has 15 courses): the other way, from the ramp table's other Hakone start, 24 (HkFor: area 61, 380 m
   * in), down to the bottom, one way: HAKONE_HOMEWARD's stage and length, a ranking slot of its own (15) and a course id after the arcade's (15) */
  { 373, 61, 380000.0f, 15, 0.0f, 16 },
};
/* the course select's 15 cards, in the arcade's menu order (nsMenuCheck::taCourseIDFromMenuOrder): each card's course here */
static const signed char CARD_COURSE[CAR_COURSES] = { 0, 1, 2, 3, 4, 12, 5, 13, 6, 7, 8, 9, 14, 15, 10, 11 };

int car_course_id(int course) { return course >= 0 && course < CAR_COURSES ? COURSES[course].id : 0; }
int car_card_course(int card) { return card >= 0 && card < CAR_COURSES ? CARD_COURSE[card] : 0; }
int car_course_road(int course) { return course == 12 ? 4 : course == 13 ? 5 : course == 14 || course == 15 ? 9 : course >= 0 && course < CAR_CARDS ? course : 0; }
int car_course_ta_slot(int course) {
  if (course < 0 || course >= CAR_COURSES) return -1;
  if (COURSES[course].slot1) return COURSES[course].slot1 - 1;
  return COURSES[course].stage - TA_STAGE0 < 15u ? (int)(COURSES[course].stage - TA_STAGE0) : -1;
}

/* EAreaId by city (the area names' prefixes): Os 1..9, Hk 58..61, Nk 62..69, Fk 70..73 */
int car_area_city(int area) {
  if (area >= 1 && area <= 9) return CAR_OSAKA;
  if (area >= 58 && area <= 61) return CAR_HAKONE;
  if (area >= 62 && area <= 69) return CAR_NAGOYA;
  if (area >= 70 && area <= 73) return CAR_FUKUOKA;
  return CAR_TOKYO;
}

int car_course_city(int course) { return course >= 0 && course < CAR_COURSES ? car_area_city((int)COURSES[course].area) : CAR_TOKYO; }

const car_spec CAR_SPEC_FD3S = { 5u, 5, { 690.0f, 298.3f, 1285.0f, 684.9f, 298.3f, -1065.2f }, 5, 24, 10 };

int car_tune_hp(int stock_hp, int power) {
  /* the table at 0x9736a60 (gauge_pow_to_Horse's too) */
  static const short HP[CAR_TUNE_MAX + 1] = { 0,   360, 400, 420, 450, 470, 500, 530, 550, 580, 600, 620, 640,
                                              660, 680, 700, 720, 740, 760, 780, 800, 810, 815, 820, 825 };
  if (power <= 0) return stock_hp;
  return HP[power > CAR_TUNE_MAX ? CAR_TUNE_MAX : power];
}

int car_tune_grade(int power, int handling) {
  int d = handling - power;
  return d <= -8 ? CAR_GRADE_DG : d <= -4 ? CAR_GRADE_D : d <= 3 ? CAR_GRADE_B : d <= 7 ? CAR_GRADE_G : CAR_GRADE_HG;
}

/* the traffic's ECarType (42..45) to its model */
static const int TRAFFIC_MODEL[4] = { CAR_TRAFFIC_RC2, CAR_TRAFFIC_NZE121, CAR_TRAFFIC_KZH100G, CAR_TRAFFIC_TRUCK };
#define TRAFFIC_TYPE0 42u
#define TRAFFIC_SLOT0 4 /* COtherGen's cars are 4..15 (0..3 the player and the rivals) */

#ifndef FURA_LITE
#include "owngears.h"
#endif
static struct {
  char image[1024], config[1024];
  int course;
  car_spec spec;
  uint32_t m, gen, gin, gin_ptr, disp, eff, cam, mirror, jct, info_race, info_map, info_sign, info_jct, jct_line, lines, ten_line;
  float jct_saved[3][3];
  int jct_prev;
  int view;
  int manual, lever, top_lever; /* lever 0..gears-1, -1 = neutral */
#ifndef FURA_LITE
  og_state og; /* a modded car's own gears */
#endif
  int traffic_model[CAR_TRAFFIC];
  int oncomer_model[CAR_ONCOMER]; /* the oncoming lane's cars' models by id (on_oncomer_setup) */
  int has_rival, n_rival;
  int ten_stage, ten_level; /* car_set_ten: the 10-in-a-row's EStage (0: not one) and level */
  int n_ten;
  uint32_t info_ten;
  car_rival ten[CAR_TEN_RIVALS];
  car_rival rival[CAR_RIVALS];
  /* car_set_versus: the link race's machines (vs_n others), ramp, km and seed */
  int vs_on, vs_pcb, vs_n, vs_ramp;
  unsigned char vs_grid[CAR_VERSUS_MAX]; /* car_versus_grid: the start place of each pcb */
  int ta_traffic; /* car_set_ta_traffic */
  int vs_race; /* the link's cars in the race now (0: not a versus) */
  float vs_km;
  unsigned vs_seed;
  car_link_car vs[CAR_OTHERS];
  car_link_io vs_io;
  /* a versus of more than 4 (carbig.h): the cars past the arcade's three (0: not one), theirs, their CLxPcb entries, all the others' packets; the junctions
   * this copy has taken; the first rival's odometer while it is lent */
  int big, big_jct, big_lent;
  uint32_t big_lx, big_e, big_rx, big_pace;
  float big_odo0;
  /* car_set_ghost: the next race's ghost (tg_set), and the race now is a ghost battle (tg): its run saved (tg_saved), the frames since its end */
  car_ghost ghost;
  int tg_set, tg, tg_saved, tg_over;
  int ta_rec; /* a time attack whose run is recorded (car_ta_run) */
  uint32_t info_tg;
  uint32_t info_story, result, first_pt, title_log;
  float steer_held;
  int ai_on;
  uint16_t ai_yaw; /* car_read_road: where the nose pointed the last step */
  int traffic_read; /* ... read since the last step already */
  float traffic_odo[CAR_TRAFFIC], traffic_mps[CAR_TRAFFIC]; /* car_read_traffic_road: last step's place and the speed from it */
  /* Dynamic Chase, Action, Drift & Drone Cam state (per-sim so 2P-4P split-screen is independent) */
  float chase_yaw, chase_yaw_v, chase_dist, chase_fov;
  float action_roll, action_lat, action_prev_kmh, action_phase;
  float drone_pos[3], drone_vel[3], drone_roll, drone_phase;
  int drone_init;
  float hood_max_y, hood_max_z;
  int idle_frames, cine_on;
  float cine_t, last_kmh, cine_bar; /* SHOWCASE: its seconds (< 0: the race's picture still, fading), how far its bars are in */
  int cine_wait;                    /* ... steps it stayed black for the map to be read */
  int cine_k, cine_shot, cine_flip; /* ... the shot's number, which one it is, its side */
  int chase_init;
  struct { uint32_t hit, orig_poly, scaled_poly; float scale; } lab_hb[64];
  uint32_t lab_hb_pool;
  int lab_hb_n;
  float lab_orig_yaw_inv_i;
  int freeroam_unchained;
  int roam_no_traffic; /* car_set_roam_traffic(0): Open Roam without the traffic and the oncoming cars */
  int custom_route_on, custom_area, custom_traffic;
  int route_fix; /* a Tier A route was set: car_start spreads CTimeKeeper's checkpoints over it (the last is the goal) */
  float custom_start_m, custom_len_m;
  /* Custom Open-World Map overlay on original phys_rc.c CMachine physics */
  int cmap_on;
  const col_world *cmap_world;
  float cmap_pos[3];      /* display units (10 du = 1 m) */
  float cmap_vy;          /* display units / s */
  float cmap_yaw, cmap_pitch, cmap_roll, cmap_yaw_rate, cmap_lat_ms, cmap_rev_ms;
  float cmap_prev_phy_pos[3];
  float cmap_prev_phy_yaw;
  int cmap_prev_yaw_ok;
  int cmap_recentered;
  int cmap_warped; /* the car was put somewhere: that step's displacement is not speed */
  float cmap_last_fwd, cmap_last_lat, cmap_last_dyaw;
  float cmap_vis_y, cmap_ride_h, cmap_ramp_vy;
  float cmap_cam_yaw, cmap_cam_y, cmap_cam_at_y;
  int cmap_cam_init;
  /* Infinite-arena anchor on Wangan East straightaway (keeps original phys_rc.c steering/drift
   * 100% active while preventing Wangan walls or LimitReverse from ever triggering!) */
  int cmap_anchor_ok;
  float cmap_anchor_pos[3];
  float cmap_anchor_disp[3];
  float cmap_anchor_e[3];
  float cmap_anchor_q[4];
  float cmap_anchor_m[16];
  float cmap_anchor_inv[16];
  uint16_t cmap_anchor_phi;
  float cmap_anchor_yaw;
  float cmap_anchor_odo;
  float cmap_kill_y;
  float cmap_safe_pos[3];
  float cmap_safe_yaw;
  float cmap_safe_t;
  int cmap_on_ground;
  int cmap_native;        /* this map drives on the arcade's own physics (cmapphys.c), not the projection below */
  int ready;
  float rmap_x[CAR_OTHERS], rmap_z[CAR_OTHERS]; /* rival_map: where each rival's arrow last turned, and if it was there */
  int rmap_had[CAR_OTHERS];
} P = { .view = CAR_VIEW_BEHIND };

/* CUSTOM MAP PHYSICS: 1 NATIVE (the arcade's machine on the map's ground and walls, cmapphys.c; experimental), 0 CLASSIC
 * (the machine on a hidden straight, its speed and turn projected onto the map). Test: MT3DX_CMAP_CLASSIC=1 forces CLASSIC. */
static int cmap_native_want = 1;
void car_set_cmap_native(int on) { cmap_native_want = on != 0; }
int car_cmap_native(void) { return P.cmap_on && P.cmap_native; }

void car_set_freeroam_unchained(int on) { P.freeroam_unchained = on ? 1 : 0; }
int car_freeroam_unchained(void) { return P.freeroam_unchained; }
void car_set_roam_traffic(int on) { P.roam_no_traffic = !on; }
void car_set_custom_route(int area, float start_m, float length_m, int traffic) {
  P.custom_route_on = (area > 0 && length_m > 100.0f) ? 1 : 0;
  P.custom_area = area;
  P.custom_start_m = start_m;
  P.custom_len_m = length_m;
  P.custom_traffic = traffic ? 1 : 0;
}

void car_custom_map_teleport(const float pos_m[3], float yaw_deg) {
  float x = pos_m ? pos_m[0] * 10.0f : 0.0f;
  float y = pos_m ? pos_m[1] * 10.0f : 20.0f;
  float z = pos_m ? pos_m[2] * 10.0f : 0.0f;
  if (P.cmap_world && P.cmap_world->map) {
    float gy = 0.0f;
    if (col_ground_ex(P.cmap_world, x, z, y + 60.0f, y - 500.0f, &gy, NULL, NULL)) y = gy;
    else if (col_ground_ex(P.cmap_world, x, z, 1e5f, -1e5f, &gy, NULL, NULL)) y = gy;
  }
  P.cmap_pos[0] = x; P.cmap_pos[1] = y; P.cmap_pos[2] = z;
  P.cmap_vy = 0.0f;
  P.cmap_vis_y = y;
  P.cmap_ride_h = 2.8f;
  P.cmap_ramp_vy = 0.0f;
  P.cmap_yaw = yaw_deg * (3.14159265f / 180.0f);
  P.cmap_pitch = 0.0f;
  P.cmap_roll = 0.0f;
  P.cmap_yaw_rate = 0.0f;
  P.cmap_lat_ms = 0.0f;
  P.cmap_rev_ms = 0.0f;
  P.cmap_on_ground = 1;
  P.cmap_prev_yaw_ok = 0;
  P.cmap_recentered = 0;
  P.cmap_last_fwd = P.cmap_last_lat = P.cmap_last_dyaw = 0.0f;
  P.cmap_cam_yaw = P.cmap_yaw;
  P.cmap_cam_y = y + 2.8f;
  P.cmap_cam_at_y = y + 2.8f;
  P.cmap_cam_init = 0;
  P.cmap_safe_pos[0] = x; P.cmap_safe_pos[1] = y; P.cmap_safe_pos[2] = z;
  P.cmap_safe_yaw = P.cmap_yaw;
  P.cmap_safe_t = 0.0f;
  P.cmap_warped = 1;
}

void car_custom_map_attach(const void *col_world_ptr, const float spawn_pos_m[3], float spawn_yaw_deg, float kill_y_m) {
  P.cmap_world = (const col_world *)col_world_ptr;
  P.cmap_on = (P.cmap_world && P.cmap_world->map) ? 1 : 0;
  P.cmap_native = P.cmap_on && cmap_native_want && cmapphys_available() && !getenv("MT3DX_CMAP_CLASSIC");
  cmapphys_detach();
  P.cmap_kill_y = kill_y_m * 10.0f;
  if (P.cmap_on) car_custom_map_teleport(spawn_pos_m, spawn_yaw_deg);
}

void car_custom_map_detach(void) {
  cmapphys_detach();
  P.cmap_native = 0;
  P.cmap_on = 0;
  P.cmap_world = NULL;
  P.cmap_anchor_ok = 0;
}

void car_custom_map_reset(void) {
  if (!P.cmap_on) return;
  P.cmap_warped = 1;
  if (P.cmap_native && cmapphys_active()) {
    const float at[3] = { P.cmap_safe_pos[0], P.cmap_safe_pos[1] + 2.0f, P.cmap_safe_pos[2] };
    cmapphys_place(at, P.cmap_safe_yaw);
    P.cmap_safe_t = 0.0f;
    return;
  }
  P.cmap_pos[0] = P.cmap_safe_pos[0];
  P.cmap_pos[1] = P.cmap_safe_pos[1] + 2.0f;
  P.cmap_pos[2] = P.cmap_safe_pos[2];
  P.cmap_vis_y = P.cmap_pos[1];
  P.cmap_vy = 0.0f;
  P.cmap_ramp_vy = 0.0f;
  P.cmap_yaw = P.cmap_safe_yaw;
  P.cmap_pitch = 0.0f;
  P.cmap_roll = 0.0f;
  P.cmap_prev_yaw_ok = 0;
  P.cmap_recentered = 0;
  P.cmap_last_fwd = P.cmap_last_lat = P.cmap_last_dyaw = 0.0f;
  P.cmap_cam_init = 0;
  if (P.ready && P.m) {
    WF(P.m + 0xab0u, 0.0f); WF(P.m + 0xab4u, 0.0f); WF(P.m + 0xab8u, 0.0f);
    WF(P.m + 0xac8u, 0.0f); WF(P.m + 0xad0u, 0.0f);
    WF(P.m + 0x7a8u, 0.0f);
  }
}

void car_skip_countdown(car_state *c) {
  if (!P.ready || !P.m) return;
  int was_cmap = P.cmap_on;
  P.cmap_on = 0;
  car_input zero_in;
  memset(&zero_in, 0, sizeof zero_in);
  for (int i = 0; i < 360; ++i) {
    car_update(c, &zero_in);
    if (c->race.play_state == 2 && c->race.countdown <= 0.0f) break;
  }
  /* Stop the rolling start momentum cleanly so the player launches from standstill immediately */
  WF(P.m + 0xab0u, 0.0f); WF(P.m + 0xab4u, 0.0f); WF(P.m + 0xab8u, 0.0f);
  WF(P.m + 0xac8u, 0.0f); WF(P.m + 0xad0u, 0.0f);
  WF(P.m + 0x7a8u, 0.0f);
  P.cmap_on = was_cmap;
  P.cmap_prev_yaw_ok = 0;
  P.cmap_anchor_ok = 0;
  if (P.cmap_on && P.cmap_native) {
    /* the machine leaves the course for the map's spawn: from here its ground, walls and tracker are cmapphys.c's */
    cmapphys_attach(P.m, P.cmap_world);
    if (!cmapphys_place(P.cmap_pos, P.cmap_yaw)) P.cmap_native = 0;
    P.cmap_safe_pos[0] = P.cmap_pos[0], P.cmap_safe_pos[1] = P.cmap_pos[1], P.cmap_safe_pos[2] = P.cmap_pos[2];
    P.cmap_safe_yaw = P.cmap_yaw;
    P.cmap_safe_t = 0.0f;
    if (P.cmap_native) {
      fprintf(stderr, "custom map: NATIVE physics (the arcade's machine on the map)\n");
      read_body(c);
      return;
    }
  }
  if (P.cmap_on) {
    fprintf(stderr, "custom map: CLASSIC physics (projected)\n");
    /* Capture Wangan East straightaway anchor for infinite-arena recentering */
    P.cmap_anchor_pos[0] = MF(P.m + 0xa98u);
    P.cmap_anchor_pos[1] = MF(P.m + 0xa9cu);
    P.cmap_anchor_pos[2] = MF(P.m + 0xaa0u);
    P.cmap_anchor_disp[0] = c->body[12];
    P.cmap_anchor_disp[1] = c->body[13];
    P.cmap_anchor_disp[2] = c->body[14];
    for (int j = 0; j < 3; ++j) P.cmap_anchor_e[j] = MF(P.m + 0x798u + 4u * (uint32_t)j);
    for (int j = 0; j < 4; ++j) P.cmap_anchor_q[j] = MF(P.m + 0x9f4u + 4u * (uint32_t)j);
    for (int j = 0; j < 16; ++j) {
      P.cmap_anchor_m[j] = MF(P.m + 0xa0cu + 4u * (uint32_t)j);
      P.cmap_anchor_inv[j] = MF(P.m + 0xa4cu + 4u * (uint32_t)j);
    }
    P.cmap_anchor_phi = M16(P.m + 0xa94u);
    P.cmap_anchor_yaw = c->yaw;
    P.cmap_anchor_odo = MF(P.m + 0x970u);
    P.cmap_anchor_ok = 1;
    car_update(c, &zero_in);
  }
}

static int chase_feel_mode = 1; /* 0 = TIGHT, 1 = BALANCED, 2 = LOOSE */
static int chase_dist_mode = 0; /* 0 = NEAR, 1 = MEDIUM, 2 = FAR, 3 = HIGH */
static car_lab_cfg LAB = { 0, 1.0f, 1.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f, 0, 0 };
void car_lab_set(const car_lab_cfg *cfg) {
  if (!cfg || !cfg->active) { car_lab_reset(); return; }
  LAB = *cfg;
  if (LAB.car_scale < 0.25f) LAB.car_scale = 0.25f;
  if (LAB.car_scale > 3.0f) LAB.car_scale = 3.0f;
  if (LAB.power_mul < 0.25f) LAB.power_mul = 0.25f;
  if (LAB.power_mul > 3.0f) LAB.power_mul = 3.0f;
  if (LAB.grip_mul < 0.20f) LAB.grip_mul = 0.20f;
  if (LAB.grip_mul > 3.0f) LAB.grip_mul = 3.0f;
  if (LAB.turn_mul < 0.25f) LAB.turn_mul = 0.25f;
  if (LAB.turn_mul > 3.0f) LAB.turn_mul = 3.0f;
  if (LAB.sim_speed < 0.25f) LAB.sim_speed = 0.25f;
  if (LAB.sim_speed > 2.0f) LAB.sim_speed = 2.0f;
}
static int lab_test_inited = 0, lab_test_on = 0, lab_test_gas = 0;
static float lab_test_steer = 0.0f;
static car_lab_cfg lab_test_cfg = { 0, 1.0f, 1.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f, 0, 0 };
static void lab_test_parse(void) {
  if (lab_test_inited) return;
  lab_test_inited = 1;
  const char *e = getenv("MT3DX_LAB_TEST");
  if (!e || !*e) return;
  lab_test_on = 1;
  lab_test_cfg = (car_lab_cfg){ 1, 1.0f, 1.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f, 0, 0 };
  const char *p = e;
  while (*p) {
    if (!strncmp(p, "active=", 7)) lab_test_cfg.active = atoi(p + 7);
    else if (!strncmp(p, "scale=", 6)) lab_test_cfg.car_scale = (float)atof(p + 6);
    else if (!strncmp(p, "penalty=", 8)) lab_test_cfg.speed_penalty = atoi(p + 8);
    else if (!strncmp(p, "power=", 6)) lab_test_cfg.power_mul = (float)atof(p + 6);
    else if (!strncmp(p, "grip=", 5)) lab_test_cfg.grip_mul = (float)atof(p + 5);
    else if (!strncmp(p, "turn=", 5)) lab_test_cfg.turn_mul = (float)atof(p + 5);
    else if (!strncmp(p, "speed=", 6)) lab_test_cfg.sim_speed = (float)atof(p + 6);
    else if (!strncmp(p, "notraf=", 7)) lab_test_cfg.no_traffic = atoi(p + 7);
    else if (!strncmp(p, "camfix=", 7)) lab_test_cfg.cam_fixed = atoi(p + 7);
    else if (!strncmp(p, "gas=", 4)) lab_test_gas = atoi(p + 4);
    else if (!strncmp(p, "steer=", 6)) lab_test_steer = (float)atof(p + 6);
    while (*p && *p != ',') ++p;
    if (*p == ',') ++p;
  }
}

void car_lab_reset(void) {
  lab_test_parse();
  if (lab_test_on) { LAB = lab_test_cfg; return; }
  LAB = (car_lab_cfg){ 0, 1.0f, 1.0f, 0, 1.0f, 1.0f, 1.0f, 1.0f, 0, 0 };
}
const car_lab_cfg *car_lab_get(void) { return &LAB; }
#ifdef FURA_LITE
void car_chase_feel(int feel) { (void)feel; chase_feel_mode = 1; }
void car_chase_dist(int dist) { (void)dist; chase_dist_mode = 0; }
void car_hood_bounds(float max_y, float max_z) { (void)max_y; (void)max_z; }
int car_cinematic_toggle(void) { return -1; }
#else
void car_chase_feel(int feel) { chase_feel_mode = feel < 0 ? 0 : feel > 2 ? 2 : feel; }
void car_chase_dist(int dist) { chase_dist_mode = dist < 0 ? 0 : dist > 3 ? 3 : dist; }
void car_hood_bounds(float max_y, float max_z) { P.hood_max_y = max_y; P.hood_max_z = max_z; }
static float (*cine_way)(const float a[3], const float b[3], float r);
static int (*cine_ready)(const float p[3], float r);
void car_showcase_way(float (*way)(const float a[3], const float b[3], float r), int (*ready)(const float p[3], float r)) { cine_way = way, cine_ready = ready; }
static void cine_start(void) { P.cine_on = 1, P.cine_t = -SC_LEAD, P.cine_k = -1, P.cine_wait = 0; }
int car_cinematic_toggle(void) {
  if (P.cine_on) { P.cine_on = 0; P.idle_frames = 0; return 0; }
  if (P.last_kmh < 4.5f) { cine_start(); return 1; }
  return -1; /* moving too fast */
}
#endif
void car_cinematic_clear(void) { P.cine_on = 0; P.idle_frames = 0; }

static uint32_t fbits(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }

/* cdecl call into recompiled code, with arguments on the emulated stack */
static uint32_t call(void (*fn)(void), int n, ...) {
  uint32_t a[10];
  va_list ap;
  va_start(ap, n);
  for (int i = 0; i < n; i++) a[i] = va_arg(ap, uint32_t);
  va_end(ap);
  esp = RC_STACK_TOP - 0x1000 - 4 * n - 4;
  W32(esp, 0x20200000u);
  for (int i = 0; i < n; i++) W32(esp + 4 + 4 * i, a[i]);
  fn();
  return eax;
}

unsigned car_data_hash(void) {
  static unsigned h;
  static int done;
  if (done) return h;
  done = 1;
  FILE *f = fopen(P.image, "rb");
  if (!f) return h = 0;
  unsigned char b[65536];
  unsigned x = 2166136261u;
  for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;)
    for (size_t i = 0; i < n; ++i) x = (x ^ b[i]) * 16777619u;
  fclose(f);
  if (getenv("MT3DX_DATA_HASH")) x = (unsigned)strtoul(getenv("MT3DX_DATA_HASH"), NULL, 16); /* (test: as modded data) */
  fprintf(stderr, "race data: %08x (%s)\n", x, car_data_stock(x) ? "stock" : "not a stock one: versus only with the same data");
  return h = x;
}

int car_data_stock(unsigned hash) {
  /* phys.img of the Export main (aac96862...) and of the Japan main (22b9bbcc...), as setup makes it (tools/recomp/mkimage.py: a change
   * there changes these; two players with the same data race whatever its hash) */
  return hash == 0x36147c22u || hash == 0x23fa0f6du;
}

int car_init(const char *data_dir, char *err, int err_len) {
  snprintf(P.image, sizeof P.image, "%s/phys.img", data_dir);
  /* yt::CConfigLoader's files: data_dir/carconfig (the story's rivals, the 10-in-a-row) */
  snprintf(P.config, sizeof P.config, "%s", data_dir);
  rc_config_dir = P.config;
  FILE *f = fopen(P.image, "rb");
  if (!f) {
    snprintf(err, err_len, "cannot load %s", P.image);
    return -1;
  }
  fclose(f);
  return 0;
}

/* CSeq::Init: STireDimension, normally from the display model: front (x, radius, z), rear, spokes; mm */
static void lx_override(void);
static void big_receive(void);
static void big_reset(void);
static void on_hook(uint32_t at) {
  if (at == COMPENSATE_HOOK) {
    if (P.big) big_receive();
    else lx_override();
    return;
  }
  if (at == GHOST_TIRE_HOOK || at == TARGET_TIRE_HOOK) {
    uint32_t tire = M32(esp + (at == TARGET_TIRE_HOOK ? 8u : 0x10u));
    for (int i = 0; i < 6; i++) WF(tire + 4 * i, P.rival[0].tyres[i]);
    W32(tire + 0x18, (uint32_t)P.rival[0].spokes);
    return;
  }
  if (at == RIVAL_TIRE_HOOK) { /* CSeq::Init's loop over the rivals: edi the rival's number */
    const car_rival *r = &P.rival[edi >= 1 && edi <= (uint32_t)P.n_rival ? edi - 1 : 0];
    uint32_t tire = M32(esp + 0x14);
    for (int i = 0; i < 6; i++) WF(tire + 4 * i, r->tyres[i]);
    W32(tire + 0x18, (uint32_t)r->spokes);
    return;
  }
  if (at == TEN_TIRE_HOOK) {
    uint32_t k = M32(TEN_RIVAL_NO);
    if (k >= (uint32_t)P.n_ten) return;
    uint32_t tire = M32(esp + 0xc);
    for (int i = 0; i < 6; i++) WF(tire + 4 * i, P.ten[k].tyres[i]);
    W32(tire + 0x18, (uint32_t)P.ten[k].spokes);
    return;
  }
  if (at != TIRE_HOOK) return;
  uint32_t tire = ebp - TIRE_FRAME;
  for (int i = 0; i < 6; i++) WF(tire + 4 * i, P.spec.tyres[i]);
  W32(tire + 0x18, (uint32_t)P.spec.spokes);
  /* the cars after it, 0x1c apart (ebp-0xb8, -0x9c, -0x80): yt::GetTireDimension's for cars 1..3
   * (clCarDispManager::getRivalTireParam, the display side's). The realtime movies' ghosts take
   * them (the loop at 0x898bc15: CGhostSetting::GetSettingPt with car i's); unset, their tyres
   * stood nowhere (NaN) */
  for (int k = 0; k < P.n_rival && k < 3; ++k) {
    uint32_t t = tire + 0x1cu * (uint32_t)(k + 1);
    for (int i = 0; i < 6; i++) WF(t + 4 * i, P.rival[k].tyres[i]);
    W32(t + 0x18, (uint32_t)P.rival[k].spokes);
  }
  /* in a versus the link's cars (CSeq::Init's loop at 0x898e800: yt::CLxRivalSetting::GetSettingPt
   * with car k + 1's) */
  for (int k = 0; P.vs_on && k < P.vs_n && k < CAR_RIVALS; ++k) {
    uint32_t t = tire + 0x1cu * (uint32_t)(k + 1);
    for (int i = 0; i < 6; i++) WF(t + 4 * i, P.vs[k].tyres[i]);
    W32(t + 0x18, (uint32_t)P.vs[k].spokes);
  }
}

void car_set_ta_traffic(int on) { P.ta_traffic = on != 0; }

/* a run's samples (yt::CSampler::Load): stored as bytes each the sum of those before it (mod 256), byte j of sample i at j * n + i; each an
 * SSampleInfo070426 (its Print's fields): +0 the odometer, +4 across the road, +8 the height, +0xc the speed, +0x20 the wall, +0x24 / +0x28 the hits
 * (floats), +0x18 4, +0x1c the area (an index into yt::pAreaAry), +0x2e the hit's type. The replay trusts them: one out of range reads anywhere
 * (a run off a server is anyone's). The ranges hold every run the arcade's ghosts and this port's recorded (1081 runs looked at, Dec 2026) */
static int samples_ok(const unsigned char *raw, uint32_t n, const unsigned char *areas, uint32_t na) {
  const size_t len = 48 * (size_t)n;
  unsigned char *d = malloc(len), *s = malloc(48);
  int ok = d && s;
  unsigned acc = 0;
  for (size_t i = 0; ok && i < len; ++i) acc = (acc + raw[i]) & 0xffu, d[i] = (unsigned char)acc;
  static const float LIM[7] = { 2e9f, 1e6f, 1e6f, 1e6f, 1e3f, 1e8f, 1e8f };
  static const int OFF[7] = { 0, 4, 8, 12, 32, 36, 40 };
  for (uint32_t i = 0; ok && i < n; ++i) {
    for (int j = 0; j < 48; ++j) s[j] = d[(size_t)j * n + i];
    for (int k = 0; ok && k < 7; ++k) {
      float f;
      memcpy(&f, s + OFF[k], 4);
      ok = f == f && f > -LIM[k] && f < LIM[k];
    }
    int32_t x18;
    uint32_t area;
    int16_t type;
    memcpy(&x18, s + 0x18, 4), memcpy(&area, s + 0x1c, 4), memcpy(&type, s + 0x2e, 2);
    ok = ok && x18 >= 0 && x18 <= 16 && type >= 0 && type <= 255;
    int in = 0;
    for (uint32_t a = 0; ok && !in && a < na; ++a) {
      uint32_t h;
      memcpy(&h, areas + 4 * a, 4);
      in = h == area;
    }
    ok = ok && in;
  }
  free(d), free(s);
  return ok;
}

int car_run_ok(const unsigned char *run, size_t len) {
  uint32_t v[2], n, sum = 0, want;
  if (!run || len < 28 || len > (4u << 20)) return 0;
  memcpy(v, run, 8);
  if (v[0] != 0x70426au || v[1] < 1 || v[1] > 64 || len < 28 + 4 * (size_t)v[1]) return 0;
  for (uint32_t i = 0; i < v[1]; ++i) {
    uint32_t a;
    memcpy(&a, run + 8 + 4 * i, 4);
    if (a >= 74u) return 0; /* (EAreaId) */
  }
  uint32_t step;
  memcpy(&step, run + 16 + 4 * v[1], 4); /* (CSampler +0x28, the sampling step: 3 in every run the arcade records; 0 divides by zero in the replay) */
  if (step < 1 || step > 60) return 0;
  memcpy(&n, run + 20 + 4 * v[1], 4);
  if (n < 2 || n > 60000u || len != 28 + 4 * (size_t)v[1] + 48 * (size_t)n) return 0;
  for (size_t i = 0; i + 4 < len; ++i) sum += run[i];
  memcpy(&want, run + len - 4, 4);
  return sum == want && samples_ok(run + 24 + 4 * v[1], n, run + 8, v[1]);
}

void car_set_ghost(const car_ghost *g) {
  P.tg_set = g != NULL;
  if (!g) return;
  P.ghost = *g;
  if (g->run && !car_run_ok(g->run, g->run_len)) {
    fprintf(stderr, "ghost battle: the ghost's run is damaged (%d bytes), the CPU drives it\n", (int)g->run_len);
    P.ghost.run = NULL, P.ghost.run_len = 0;
  }
}

/* the player's run: yt::CSampler::Save writes it to RC_RUN_OUT (rc_run_out), once */
static void ghost_save(void) {
  uint32_t s = M32(SAMPLER_PTR);
  if (P.tg_saved) return;
  P.tg_saved = 1;
  rc_run_out_len = 0;
  if (s && M32(s + 0x10) > 0) { /* (as CSeq::End does: its areas, then the file) */
    W8(s + 0x30, 0);
    call(f_89e1320, 1, s);
    call(f_89e61dc, 1, s);
  }
  rc_record = 0;
  fprintf(stderr, "%s: the run recorded, %d bytes\n", P.ta_rec ? "time attack" : "ghost battle", (int)rc_run_out_len);
}

const unsigned char *car_ta_run(size_t *len) {
  *len = 0;
  if (!P.ta_rec || !P.ready) return NULL;
  ghost_save();
  *len = rc_run_out_len;
  return rc_run_out_len ? rc_run_out : NULL;
}

const unsigned char *car_ghost_run(size_t *len) {
  *len = 0;
  if (!P.tg || !P.ready || !P.tg_over) return NULL;
  ghost_save();
  *len = rc_run_out_len;
  return rc_run_out_len ? rc_run_out : NULL;
}

void car_set_rivals(const car_rival *rivals, int n) {
  P.n_rival = n < 0 ? 0 : n > CAR_RIVALS ? CAR_RIVALS : n;
  P.has_rival = P.n_rival > 0;
  for (int i = 0; i < P.n_rival; ++i) P.rival[i] = rivals[i];
}

void car_set_ten(int stage, int level, const car_rival *rivals, int n) {
  P.ten_stage = stage;
  P.ten_level = level;
  P.n_ten = n < 0 ? 0 : n > CAR_TEN_RIVALS ? CAR_TEN_RIVALS : n;
  for (int i = 0; i < P.n_ten; ++i) P.ten[i] = rivals[i];
}

/* The versus race. clRaceThread::initJoin fills SConfigPlay's link part: +0x60 the join's
 * NoRubberBand, +0x64 this machine's place among the joined (its PCB id's), +0x68 how many others,
 * then per other machine i: +0x6c its PCB id, +0x78 its place, +0x84 its ECarType (from its card),
 * +0x90 / +0x9c its power and handling tune, and +0xa8 the race's random number; the start from
 * GetConfigRaceField_Battle(ERamp of the join ramp: table 0x9739140, +8) and the goal its distance
 * on (clNet::getJoinDist km). CSeq::Init then has CLinx::Init(+0x64, +0x68, +0x6c, +0x78). */
#define MODE_BATTLE 5u
#define CFG_LINK_NO_BAND 0x60u
#define CFG_LINK_PLACE 0x64u
#define CFG_LINK_OTHERS 0x68u
#define CFG_LINK_PCB 0x6cu
#define CFG_LINK_OTHER_PLACE 0x78u
#define CFG_LINK_CAR 0x84u
#define CFG_LINK_POWER 0x90u
#define CFG_LINK_HANDLING 0x9cu
#define CFG_LINK_RANDOM 0xa8u
#define JOIN_RAMPS RCA(9739140) /* the join ramps: {name, course, ERamp, ...} */
#define LINK_BUF 0x400u       /* clNet's race packet buffers */
void f_8992604(void); /* yt::GetBattleRaceField(ERamp) */

static void lx_reset(void); /* (below: the measuring of the arcade's latency compensation) */
static void rx_reset(void);
static void sp_reset(void);
/* The pilot drives while a versus race is paused (the others race on: the arcade's CMcPilot steers and the speed the car had is held, until the pause is left),
 * at 120 km/h at most, braking gently down to it (issue 178: the car came back far faster than the player could drive it, maybe the versus' catch-up for the car
 * left behind). on 2, the Free Cam's AUTO: PILOT: the speed held as it was */
#define AUTOP_MAX (120.0f / 3.6f)
static int AUTOP;
static float AUTOP_V;
static float autop_speed; /* (car_update's last speed, m/s) */
static float autop_gas;   /* the pilot's gas, as last given */
void car_autopilot(int on) {
  if (on && !AUTOP) AUTOP_V = on == 2 ? fmaxf(autop_speed, 15.0f) : fminf(fmaxf(autop_speed, 15.0f), AUTOP_MAX), fprintf(stderr, "versus: paused, the pilot drives at %.0f km/h\n", (double)AUTOP_V * 3.6);
  if (!on && AUTOP) fprintf(stderr, "versus: the pause is left, the car is back in hand at %.0f km/h\n", (double)autop_speed * 3.6);
  if (on && !AUTOP) autop_gas = 0.0f;
  AUTOP = on;
}
/* A versus' other cars' crashes: their packets carry no hit, so a car whose speed stays 8 m/s or more under what it was (the highest of 12 steps before the last 8) is a crash for
 * the sound (a traffic car beside you, a wall; the arcade plays it for every car near you). A stall of the packets (a few steps of no motion, then a jump) is not one: the last 8 steps
 * must all be slow. Once a second at most each. */
static struct { float pos[3]; float spd[20]; int n, cool; } RH[CAR_OTHERS];
static void rival_impacts(car_state *c) {
  for (int k = 0; k < CAR_OTHERS; ++k) {
    c->rival_impact[k] = 0.0f;
    if (!P.vs_race || !c->rival_shown[k]) {
      RH[k].n = 0;
      continue;
    }
    const float *b = c->rival_body[k] + 12;
    float spd = 0.0f;
    if (RH[k].n > 0) {
      const float dx = b[0] - RH[k].pos[0], dy = b[1] - RH[k].pos[1], dz = b[2] - RH[k].pos[2];
      spd = sqrtf(dx * dx + dy * dy + dz * dz) * 6.0f; /* (units of 0.1 m a step) */
      if (spd > 150.0f) RH[k].n = 0, spd = 0.0f; /* (a warp, not a drive) */
    }
    memcpy(RH[k].pos, b, sizeof RH[k].pos);
    if (RH[k].cool > 0) --RH[k].cool;
    if (RH[k].n == 0) {
      RH[k].n = 1;
      continue;
    }
    if (RH[k].n < 20) {
      RH[k].spd[RH[k].n++ - 1] = spd;
      continue;
    }
    for (int i = 0; i < 18; ++i) RH[k].spd[i] = RH[k].spd[i + 1];
    RH[k].spd[18] = spd;
    float top = 0.0f, recent = 0.0f;
    for (int i = 0; i < 11; ++i) top = fmaxf(top, RH[k].spd[i]);
    for (int i = 11; i < 19; ++i) recent = fmaxf(recent, RH[k].spd[i]);
    if (top - recent >= 8.0f && RH[k].cool == 0) {
      c->rival_impact[k] = top - recent;
      RH[k].cool = 90;
      fprintf(stderr, "versus: car %d lost %.1f m/s (%.0f to %.0f km/h): a crash, for the sound, race time %.2f\n", k, (double)(top - recent), (double)(top * 3.6f), (double)(recent * 3.6f), (double)c->race.total);
    }
  }
}
static float vs_time_km; /* this race's km if it is a versus (the time it starts with, first_frame) */
static int timer_off;     /* car_set_timer_off */
void car_set_timer_off(int off) { timer_off = off != 0; }
int car_timer_off(void) { return timer_off; }
static int go_all_out;    /* car_set_go_all_out */
void car_set_go_all_out(int on) { go_all_out = on != 0; }
/* The versus' traffic (the lobby's GAME SETTINGS). yt::GetpOtherDisposalConfig picks one of eight SOtherDisposalConfig (64 bytes each, 0x158 after
 * STORY_CONFIG in both builds): for a versus the 3rd, or the 8th once the cars' power and handling tunes come to 34 on average, and none (the 7th) in Hakone.
 * - byte +0: 1 a random table, 0 the cars the courses' own charts place, of which +0x34 is the share (0: none; the 7th, the time attack without traffic);
 * - +4, +8, +0xc, +0x10: cars a mm on a road of 1, 2, 3 and 4 lanes (each place of the table is filled with the odds of 160 m of it).
 * yt::COtherRandomTable::Init makes the places from the race's seed, 450 (a float beside other code's) over 18 km. All of it is the machines' own to work out,
 * so every one needs the same here. The image is loaded anew for each race: only the 450, which the car's sounds read too, is put back. */
#define TRAFFIC_CONFIG(i) (STORY_CONFIG + 0x158u + 0x40u * (uint32_t)(i))
#define TRAFFIC_CONFIG_VS 2    /* a versus' by the cars' tuning: these two */
#define TRAFFIC_CONFIG_VS_HI 7
#define TRAFFIC_CONFIG_NONE 6
#define TRAFFIC_PLACES (STORY_CONFIG + 0x5364u)
static int vs_no_traffic, vs_density;
void car_set_vs_traffic(int on, int density) {
  vs_no_traffic = !on;
  vs_density = density > 0 && density < CAR_DENSITIES ? density : CAR_DENSITY_ARCADE;
}
static void traffic_config_copy(int to, int from) {
  for (uint32_t i = 0; i < 0x40u; i += 4) W32(TRAFFIC_CONFIG(to) + i, M32(TRAFFIC_CONFIG(from) + i));
}
static void vs_traffic_setup(void) {
  if (!vs_no_traffic && vs_density == CAR_DENSITY_ARCADE) return;
  if (M32(TRAFFIC_CONFIG(TRAFFIC_CONFIG_VS)) != 1u || M32(TRAFFIC_CONFIG(TRAFFIC_CONFIG_VS_HI)) != 1u || M32(TRAFFIC_CONFIG(TRAFFIC_CONFIG_NONE)) != 0u || MF(TRAFFIC_PLACES) != 450.0f) {
    fprintf(stderr, "versus: the traffic's settings are not where they were, the arcade's kept\n");
    return;
  }
  if (vs_no_traffic) {
    traffic_config_copy(TRAFFIC_CONFIG_VS, TRAFFIC_CONFIG_NONE), traffic_config_copy(TRAFFIC_CONFIG_VS_HI, TRAFFIC_CONFIG_NONE);
    fprintf(stderr, "versus: no traffic\n");
    return;
  }
  if (vs_density >= CAR_DENSITY_HEAVY) traffic_config_copy(TRAFFIC_CONFIG_VS, TRAFFIC_CONFIG_VS_HI);
  else traffic_config_copy(TRAFFIC_CONFIG_VS_HI, TRAFFIC_CONFIG_VS);
  for (int k = 0; k < 2 && vs_density == CAR_DENSITY_LIGHT; ++k)
    for (uint32_t i = 4; i <= 0x10u; i += 4) {
      uint32_t a = TRAFFIC_CONFIG(k ? TRAFFIC_CONFIG_VS_HI : TRAFFIC_CONFIG_VS) + i;
      WF(a, 0.5f * MF(a));
    }
  if (vs_density == CAR_DENSITY_EXTREME) WF(TRAFFIC_PLACES, 900.0f);
  fprintf(stderr, "versus: traffic density %d of 4\n", vs_density);
}

static unsigned link_gone;
static int car_multi_sim(void);
static uint32_t gone_cnt[CAR_LINK_MACHINES];
static uint32_t branch_prev_state;
static int branch_wait_frames;
static unsigned branch_warned_mask;
static uint32_t peer_last_cnt[CAR_LINK_MACHINES];
static int peer_stall_frames[CAR_LINK_MACHINES];
static int peer_cnt_seen[CAR_LINK_MACHINES];
void car_set_versus(int pcb, const car_link_car *others, int n, int ramp, float km, unsigned seed, const car_link_io *io) {
  link_gone = 0;
  branch_prev_state = 0;
  branch_wait_frames = 0;
  branch_warned_mask = 0;
  memset(peer_last_cnt, 0, sizeof peer_last_cnt);
  memset(peer_stall_frames, 0, sizeof peer_stall_frames);
  memset(peer_cnt_seen, 0, sizeof peer_cnt_seen);
  lx_reset();
  P.vs_on = io != NULL; /* (n 0: FREE DRIVE, a versus of this machine alone: the arcade's CSeq runs its traffic and junction votes for one) */
  P.vs_pcb = pcb;
  for (int i = 0; i < CAR_VERSUS_MAX; ++i) P.vs_grid[i] = (unsigned char)i;
  P.vs_n = n < 0 ? 0 : n > car_versus_max() - 1 ? car_versus_max() - 1 : n;
  P.big = P.vs_n > CAR_RIVALS ? P.vs_n - CAR_RIVALS : 0;
  if (!pcb || !car_multi_sim()) big_reset(); /* (a local race's copies are set up from seat 0 on) */
  for (int i = 0; i < P.vs_n; ++i) P.vs[i] = others[i];
  P.vs_ramp = ramp < 0 || ramp >= CAR_LINK_RAMPS ? 0 : ramp;
  P.vs_km = km;
  P.vs_seed = seed;
  if (io) P.vs_io = *io;
}
#ifndef FURA_LITE
void car_versus_grid(const unsigned char place[CAR_VERSUS_MAX]) { memcpy(P.vs_grid, place, sizeof P.vs_grid); }
#endif

const char *car_link_ramp_name(int ramp) {
  if (ramp < 0 || ramp >= CAR_LINK_RAMPS || !P.ready) return "";
  return (const char *)VA(M32(M32(JOIN_RAMPS + 4u * (uint32_t)ramp)));
}

/* clNet::receiveRacePacket / sendRacePacket, the port's */
static void link_gone_step(void);
static void link_receive(void) {
  if (P.vs_io.receive) P.vs_io.receive(P.vs_io.ctx);
  link_gone_step();
}

/* FREE DRIVE: the goal moved to km ahead of the car, mid-race (CTimeKeeper's last checkpoint, which the race's distance to go and its goal
 * check read: Get2DInfoRace's remain is it less CMachine +0x970) */
void car_goal_ahead(float km) {
  uint32_t tk = M32(TIME_KEEPER_PTR), m = M32(MACHINE_PTR);
  if (!tk || !m || (int32_t)M32(tk + TK_COUNT) < 1) return;
  WF(M32(tk + TK_ODO) + 4u * (M32(tk + TK_COUNT) - 1u), MF(m + 0x970u) + km * 1000000.0f);
  fprintf(stderr, "free drive: the goal now %.0f km ahead\n", (double)km);
}

void car_link_drop(int pcb) {
  if (pcb >= 0 && pcb < CAR_LINK_MACHINES) link_gone |= 1u << pcb, gone_cnt[pcb] = 0;
}
static void link_send(void) { if (P.vs_io.send) P.vs_io.send(VA(rc_link_tx), CAR_LINK_PACKET, P.vs_io.ctx); }

/* ---- measuring the arcade's own latency compensation. CLinx::Compensate (run each frame after the packets are taken in) pushes each other machine's
 * packet forward by its estimate of the delay: position += (velocity + acceleration * t / 2) * t, from the SLxPacketRival at +0x210 of the packet
 * (position +0x10, velocity +0x48, acceleration +0x54 in it), and the rival's car and its hit are made from the result. Here: where that put the other
 * machine at this machine's frame n, against where it really was at its frame n (the packet that comes with count n, a few frames later), and the same
 * for the packet's position as it is and for the straight formula with the real age. Logged every 2 s of a race. */
#define LX_PCB_ARRAY RCA(98033e0)
#define LX_PCB_STEP 0x2bcu
#define LX_N_OTHERS (LX_PCB_ARRAY - 0x1cu)
#define LX_NCNT RCA(98033a0)
#define LX_POS 0x220u /* in the packet and in CLinx::LxPcb's copy of it */
#define LX_VEL 0x258u
#define LX_ACC 0x264u
#define LX_COUNT 0x34u
#define LX_BRANCH_DATA 0x3cu  /* SLxPacketBranch: float odo[4], float side[4] (32 bytes) */
#define LX_BRANCH_STATE 0x60u /* yt::CBranch vote state in SLxPacket (1 waiting, 2 crossed, 3 decided) */
#define BRANCH_PROC (RCA(98028e4) + 0x0cu)  /* yt::CAreaProcessorJunction* (0x98138f0 on Export) */
#define BRANCH_EARLY (RCA(9802a78) + 0x10u) /* yt::CBranch early-decide flag (0x9813a88 on Export) */
#define BRANCH_STATE (RCA(9802a78) + 0x18u) /* yt::CBranch local vote state (0x9813a90 on Export) */

/* SLxPacket::GetSum (0x89f3998): signed-byte sum over bytes [4 .. CAR_LINK_PACKET-1].
 * CLinx::ReqRecv rejects any packet in rc_link_rx whose +0 checksum does not match. */
static uint32_t lx_packet_sum(const unsigned char *pkt) {
  uint32_t sum = 0;
  for (int i = 4; i < CAR_LINK_PACKET; ++i) sum += (uint32_t)(int32_t)(int8_t)pkt[i];
  return sum;
}

/* yt::CBranch, the junction vote (CBranch::Exec 0x8996568, Japan names): its state (1 before the vote line, 2 crossed it: waits while any other
 * machine's packet still says 1, then averages every machine's SLxPacketBranch (+0x3c: float odo[4], side[4]) over the machines + 1 and decides;
 * 3 decided: waits while any other still says 2, then 1). The other machines' packets are the CLxPcb entries (LX_PCB_ARRAY, RCA(98033c4) of them). */
#define BRANCH_STATE RCA(9802a90)
#define LX_N_OTHERS RCA(98033c4)
#define LX_BRANCH 0x3cu
#define LX_BRANCH_STATE 0x60u
#define BRANCH_SILENT 30 /* frames without a packet from a machine that has not voted ... */
#define BRANCH_WAIT 45   /* ... once this one has waited this long at the vote line: it votes nothing (the road would run out first) */

#include "carbig.h"

/* a machine that left: its packets stand in the buffer parked far out of reach, the counter running on (no car on the road, nothing to hit) */
static void link_branch_step(void);
static void link_gone_step(void) {
  if (P.big) return;
  link_branch_step();
  for (int k = 0; link_gone && k < CAR_LINK_MACHINES; ++k) {
    if (!(link_gone >> k & 1u) || !rc_link_rx) continue;
    uint32_t rp = rc_link_rx + LINK_BUF * (uint32_t)k;
    if (!gone_cnt[k]) gone_cnt[k] = M32(rp + LX_COUNT);
    W32(rp + LX_COUNT, ++gone_cnt[k]);
    static const float far_away[3] = { 0.0f, -2.0e7f, 0.0f }, still[3] = { 0, 0, 0 };
    memcpy(VA(rp + LX_POS), far_away, sizeof far_away);
    memcpy(VA(rp + LX_VEL), still, sizeof still);
    W32(rp + LX_BRANCH_STATE, 0u); /* neutral CBranch vote state: never stalls State 2 (==1) or State 3 (==2) */
    W8(rp + 0x74u, 1); /* (and finished: CState::Ck_GoalWait_2_Goal waits for every machine's flag at +0x74 of its packet, which the one that left never sets) */
    W32(rp, lx_packet_sum(VA(rp))); /* valid checksum so CLinx::ReqRecv accepts the synthetic packet */
    for (int i = 0; i < CAR_LINK_MACHINES; ++i) { /* (GetRecv() is the CLxPcb entry itself, which entry by its +0x284 pcb: the game reads the flag there) */
      uint32_t e = LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i;
      if ((int)M32(e + 0x284u) == k) {
        W8(e + 0x74u, 1);
        W32(e + LX_BRANCH_STATE, 0u);
      }
    }
  }
}

/* Guard yt::CBranch::Exec() against deadlocking at a route-pick junction when a machine has left
 * or gone silent right before/at the vote line. Without this, CBranch stays stuck in State 2 waiting
 * for the gone machine's packet+0x60 != 1, CAreaProcessorJunction::DecideBranch is never called, and
 * crossing the fork hits MoveToNext -> NULL ("areas 0 0, 0.00 km" / crash). */
static void link_branch_guard(void) {
  if (!P.vs_race || !rc_link_tx || P.big) return;
  if (!M32(BRANCH_PROC)) return;
  int n_others = (int)M32(LX_N_OTHERS);
  if (n_others <= 0) return;
  if (n_others > CAR_LINK_MACHINES - 1) n_others = CAR_LINK_MACHINES - 1;

  int multi = car_multi_sim();
  for (int i = 0; i < n_others; ++i) {
    uint32_t e = LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i;
    int pcb = (int)M32(e + 0x284u);
    if (pcb < 0 || pcb >= CAR_LINK_MACHINES) continue;
    if (link_gone >> pcb & 1u) {
      peer_stall_frames[pcb] = 9999;
      uint32_t lx = M32(LX_RIVALS + 4u * (uint32_t)i);
      if (lx) W8(lx + 8u, 0); /* ensure CBranch sees dropped car off the road (odo = 0) */
    } else {
      uint32_t cnt = M32(e + LX_COUNT);
      if (!peer_cnt_seen[pcb] || cnt != peer_last_cnt[pcb]) {
        peer_cnt_seen[pcb] = 1;
        peer_last_cnt[pcb] = cnt;
        peer_stall_frames[pcb] = 0;
      } else if (peer_stall_frames[pcb] < 9999) {
        peer_stall_frames[pcb]++;
      }
    }
  }

  uint32_t bstate = M32(BRANCH_STATE);
  if (bstate != branch_prev_state) {
    branch_prev_state = bstate;
    branch_wait_frames = 0;
    branch_warned_mask = 0;
  } else if (bstate == 2u || bstate == 3u) {
    branch_wait_frames++;
  } else {
    branch_wait_frames = 0;
  }

  if (bstate == 2u) {
    int excl[CAR_LINK_MACHINES] = { 0 };
    int any_excl = 0;
    for (int i = 0; i < n_others; ++i) {
      uint32_t e = LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i;
      int pcb = (int)M32(e + 0x284u);
      if (pcb < 0 || pcb >= CAR_LINK_MACHINES) continue;
      int gone = (link_gone >> pcb & 1u) != 0;
      int silent_timeout = !multi && ((branch_wait_frames >= 35 && peer_stall_frames[pcb] >= 25) || branch_wait_frames >= 75);
      if (gone || (silent_timeout && M32(e + LX_BRANCH_STATE) == 1u)) {
        excl[i] = 1;
        any_excl = 1;
        if (!gone && !(branch_warned_mask >> pcb & 1u)) {
          branch_warned_mask |= 1u << pcb;
          fprintf(stderr, "versus junction: peer pcb %d silent during vote (wait=%d, stall=%d) - deciding without it\n",
                  pcb, branch_wait_frames, peer_stall_frames[pcb]);
        }
      }
    }
    if (any_excl) {
      /* Fill each excluded slot's SLxPacketBranch (+0x3c, 8 floats) with the exact mean of all
       * active machines so CBranch's Accumulate + Divide(n_others + 1) produces the exact unbiased
       * active average on every remaining machine. */
      float avg[8];
      memcpy(avg, VA(rc_link_tx + LX_BRANCH_DATA), sizeof avg);
      int active_n = 1;
      for (int i = 0; i < n_others; ++i) {
        if (excl[i]) continue;
        uint32_t e = LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i;
        if (M32(e + LX_BRANCH_STATE) == 1u) continue;
        float v[8];
        memcpy(v, VA(e + LX_BRANCH_DATA), sizeof v);
        for (int j = 0; j < 8; ++j) avg[j] += v[j];
        active_n++;
      }
      if (active_n > 1) {
        float inv = 1.0f / (float)active_n;
        for (int j = 0; j < 8; ++j) avg[j] *= inv;
      }
      for (int i = 0; i < n_others; ++i) {
        if (!excl[i]) continue;
        uint32_t e = LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i;
        int pcb = (int)M32(e + 0x284u);
        memcpy(VA(e + LX_BRANCH_DATA), avg, sizeof avg);
        W32(e + LX_BRANCH_STATE, 0u);
        if (rc_link_rx && pcb >= 0 && pcb < CAR_LINK_MACHINES && (link_gone >> pcb & 1u)) {
          uint32_t rp = rc_link_rx + LINK_BUF * (uint32_t)pcb;
          memcpy(VA(rp + LX_BRANCH_DATA), avg, sizeof avg);
          W32(rp + LX_BRANCH_STATE, 0u);
          W32(rp, lx_packet_sum(VA(rp)));
        }
      }
    }
  } else if (bstate == 3u) {
    /* Ensure CBranch cleanly resets from State 3 back to State 1 even if a peer dropped in State 2 */
    for (int i = 0; i < n_others; ++i) {
      uint32_t e = LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i;
      int pcb = (int)M32(e + 0x284u);
      if (pcb < 0 || pcb >= CAR_LINK_MACHINES) continue;
      int gone = (link_gone >> pcb & 1u) != 0;
      int silent_timeout = !multi && ((branch_wait_frames >= 45 && peer_stall_frames[pcb] >= 25) || branch_wait_frames >= 90);
      if ((gone || silent_timeout) && M32(e + LX_BRANCH_STATE) == 2u) {
        W32(e + LX_BRANCH_STATE, 0u);
      }
    }
  }
}

/* The junction vote with a machine that left (issues 139, 140). Its last packet stays in its CLxPcb entry (CLinx::ReqRecv takes a packet only when
 * its first word is its byte sum, which the parked one above is not), so a machine that left before voting said 1 for ever: the others waited at
 * the vote line, never decided, and drove off the end of the road into no area ("rc: bad address"); one that left in between said 2 for ever and
 * held the next junction. Here, before each step's vote: a machine that left (or, while this one waits at the line, has sent nothing for
 * BRANCH_SILENT frames) says this machine's own state, and, if it had not voted, an empty vote (zeros: the average's largest odometer is the same
 * machine's, and every machine that is left does the same, so they still agree). */
static void link_branch_step(void) {
  static int silent[CAR_LINK_MACHINES], waited;
  static uint32_t last_cnt[CAR_LINK_MACHINES];
  static int old = -1;
  if (old < 0) old = getenv("MT3DX_BRANCH_OLD") != NULL; /* (test: without this, as 1.3.0) */
  if (!rc_link_rx || !P.vs_race || old) return; /* (P.vs_race: the machines in this race besides this one; vs_on is cleared once it starts) */
  int state = (int)M32(BRANCH_STATE), n = (int)M32(LX_N_OTHERS);
  waited = state == 2 ? waited + 1 : 0;
  for (int k = 0; k < CAR_LINK_MACHINES; ++k) {
    uint32_t c = M32(rc_link_rx + LINK_BUF * (uint32_t)k + LX_COUNT);
    silent[k] = c == last_cnt[k] ? silent[k] + 1 : 0;
    last_cnt[k] = c;
  }
  if (n < 0 || n > CAR_LINK_MACHINES - 1 || state < 1 || state > 3) return;
  for (int i = 0; i < n; ++i) {
    uint32_t e = LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i;
    int k = (int)M32(e + 0x284u), theirs = (int)M32(e + LX_BRANCH_STATE);
    if (k < 0 || k >= CAR_LINK_MACHINES) continue;
    int gone = link_gone >> k & 1u, stuck = state == 2 && theirs == 1 && waited >= BRANCH_WAIT && silent[k] >= BRANCH_SILENT;
    if (!gone && !stuck) continue;
    if (theirs == 1 || state == 1) memset(VA(e + LX_BRANCH), 0, 32); /* (no vote of its own: an empty one) */
    if (theirs != state) {
      W32(e + LX_BRANCH_STATE, (uint32_t)state);
      static int said;
      if (said++ < 8) fprintf(stderr, "versus junction: machine %d %s, its vote taken as done (state %d)\n", k, gone ? "has left" : "is silent", state);
    }
  }
}
typedef struct {
  float comp[3], raw[3], lin[3];
  uint32_t cnt;
  int ok;
} lx_rec;
static lx_rec lx_ring[CAR_LINK_MACHINES][256];
static uint32_t lx_last[CAR_LINK_MACHINES];
static struct {
  double comp, raw, lin, comp_max;
  int n;
} lx_err[CAR_LINK_MACHINES];
static int lx_frames, lx_dbg_rec, lx_dbg_arr, lx_dbg_match, lx_dbg_skip[4];

static void lx_reset(void) {
  sp_reset();
  rx_reset();
  memset(lx_ring, 0, sizeof lx_ring);
  memset(lx_last, 0, sizeof lx_last);
  memset(lx_err, 0, sizeof lx_err);
  lx_frames = 0;
}

/* Right after CLinx::Compensate: each other machine's position (and odometer) put where it is NOW by the packet's age (this machine's frame
 * counter less the packet's: the clocks are locked to the host's, so that is the delay), from the packet as it came (rc_link_rx), not by Compensate's
 * own estimate of the delay (half the round trip from acks, which measured 1.5 m out at 70 m/s where this is 4 cm out). The velocity and acceleration
 * stay the packet's: the hit uses them. */
static int lx_ovr_n, lx_skipped; /* (the packets Compensate was left to: too old, or from too far ahead) */
/* the other cars' angles (CEuler: three 16-bit angles, 65536 to a turn): their rate per frame from the packets (sp_look), and the prediction of the turn by the
 * packet's age (lx_override); MT3DX_ANG=0 turns the prediction off */
#define AN_RATE_MAX 4096.0f /* 22 degrees a frame */
#define AN_DAMP 0.8f
#define AN_MAX 8192.0f /* the most a prediction turns an angle, 45 degrees */
static int16_t an_prev[CAR_LINK_MACHINES][3];
static uint32_t an_prev_cnt[CAR_LINK_MACHINES];
static float an_rate[CAR_LINK_MACHINES][3];
static int an_ok[CAR_LINK_MACHINES], an_on = 1;
static uint32_t lx_hook_cnt; /* the frame counter as the hook saw it (it ticks after: the scoring keys by this one) */
static uint32_t lx_contact_cnt = 0xffffffffu; /* the frame of the last contact (car_link_contact) */
static struct {
  double sum, max;
  int n;
} lx_bk[4]; /* the used prediction's error by the frames since a contact: 0-5, 6-15, 16-30, 31-120 */
/* ---- the other car's reaction to a contact (Newton's third law on the prediction). A contact is decided on each machine against the prediction of the
 * other car, and each machine's own car gets its impulse; the other car's own machine does the same for it, but that reaction reaches here a packet's
 * age later, and until then the prediction runs on straight (half a metre out for the first frames, metres at worst: the bounce). So when this car's
 * velocity changes suddenly with the other close, and away from it, the other car is given the equal and opposite change (equal masses) in the
 * prediction, from that frame on, for as long as the packets in hand were sent before it (the first sent after carry the other machine's own reaction).
 * MT3DX_REACT=<factor> scales it (default 1, 0 off). */
#define RX_MAX 16
#define RX_DV_MIN 500.0f   /* mm/s a frame: the change of velocity of a hit (0.5 m/s, as car.c's cues) */
#define RX_NEAR_MM 4200.0f /* the centres' distance within which a change of velocity is this car's: the cars are 4.5 m long */
#define RX_DV_MAX 6000.0f  /* a change of velocity past this (6 m/s a frame) is a wall or a crash, not a touch: no reaction is made of it */
#define RX_POS_MAX 1500.0f /* the most the reactions move the prediction, mm */
#define RX_START_FRAMES 600 /* the grid, the countdown and the launch: the cars touch there and the reaction is left out */
#define RX_BLEND 4 /* frames over which the given reaction fades as the packets with the real one arrive */
typedef struct {
  uint32_t f; /* the frame of the contact (the hook's counter) */
  float dx, dz; /* the other car's change of velocity, mm/s */
} rx_contact;
static rx_contact rx_list[CAR_LINK_MACHINES][RX_MAX];
static int rx_n[CAR_LINK_MACHINES];
static float rx_factor = 1.0f, rx_pm[3], rx_pv[3];
static int rx_have_pm, rx_have_pv, rx_logged;

static void rx_reset(void) {
  memset(rx_list, 0, sizeof rx_list);
  memset(rx_n, 0, sizeof rx_n);
  rx_have_pm = rx_have_pv = rx_logged = 0;
  const char *e = getenv("MT3DX_REACT");
  rx_factor = e ? (float)atof(e) : 1.0f;
  e = getenv("MT3DX_ANG");
  an_on = e ? atoi(e) != 0 : 1;
}

/* after the arcade frame: this car's velocity from its position, and whether it changed like a hit with a close car */
static void rx_detect(void) {
  if (car_multi_sim()) return; /* local lockstep split-screen has 0 ms latency; single-instance statics collide across sims */
  float pm[3] = { MF(P.m + 0x408u), MF(P.m + 0x40cu), MF(P.m + 0x410u) };
  int ok = rx_have_pm;
  float v[3] = { (pm[0] - rx_pm[0]) * 60.0f, (pm[1] - rx_pm[1]) * 60.0f, (pm[2] - rx_pm[2]) * 60.0f };
  if (ok && rx_have_pv && lx_hook_cnt > RX_START_FRAMES) { /* this car moved by more than its velocity gives: the game pushed it (a hit's separation), not driving */
    float jx = pm[0] - (rx_pm[0] + rx_pv[0] * (1.0f / 60.0f)), jz = pm[2] - (rx_pm[2] + rx_pv[2] * (1.0f / 60.0f)), jl = sqrtf(jx * jx + jz * jz);
    static int jumps, logged;
    if (jl > 150.0f) {
      float nearest = 1e9f;
      for (int i = 0; i < CAR_LINK_MACHINES; ++i) {
        uint32_t e = LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i;
        int pcb = (int)M32(e + 0x284);
        if (pcb < 0 || pcb >= CAR_LINK_MACHINES || !VA(e + 0x290)[0]) continue;
        float ox = pm[0] - MF(e + LX_POS), oz = pm[2] - MF(e + LX_POS + 8), d = sqrtf(ox * ox + oz * oz);
        if (d < nearest) nearest = d;
      }
      jumps++;
      if (logged < 50) {
        logged++;
        NETLOG("versus own jump: this car moved %.2f m past its velocity (the %d-th), the other car %.1f m away, %d frames after my last contact\n", (double)jl * 0.001, jumps, nearest < 1e8f ? (double)nearest * 0.001 : -1.0,
                lx_contact_cnt == 0xffffffffu ? -1 : (int)(int32_t)(lx_hook_cnt - lx_contact_cnt));
      }
    }
  }
  memcpy(rx_pm, pm, sizeof pm);
  rx_have_pm = 1;
  if (!ok) return;
  float dvx = v[0] - rx_pv[0], dvz = v[2] - rx_pv[2], dv = sqrtf(dvx * dvx + dvz * dvz);
  int had = rx_have_pv;
  memcpy(rx_pv, v, sizeof v);
  rx_have_pv = 1;
  if (!had || rx_factor <= 0.0f || dv < RX_DV_MIN || dv > RX_DV_MAX || lx_hook_cnt < RX_START_FRAMES) return;
  for (int i = 0; i < CAR_LINK_MACHINES; ++i) {
    uint32_t e = LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i;
    int pcb = (int)M32(e + 0x284);
    if (pcb < 0 || pcb >= CAR_LINK_MACHINES || !VA(e + 0x290)[0]) continue;
    float ox = pm[0] - MF(e + LX_POS), oz = pm[2] - MF(e + LX_POS + 8), d = sqrtf(ox * ox + oz * oz);
    if (d > RX_NEAR_MM || d < 1.0f) continue;
    if (dvx * ox + dvz * oz < 0.3f * dv * d) continue; /* (pushed towards it, or sideways: a wall's, not its) */
    if (rx_n[pcb] >= RX_MAX) continue;
    float k = rx_factor;
    rx_contact *c = &rx_list[pcb][rx_n[pcb]++];
    c->f = lx_hook_cnt, c->dx = -dvx * k, c->dz = -dvz * k;
    if (rx_logged++ < 40) NETLOG("versus react: contact at frame %u with pcb %d, %.1f m away: my change of velocity %.2f %.2f m/s, its %.2f %.2f m/s\n", c->f, pcb, (double)d * 0.001, (double)dvx * 0.001, (double)dvz * 0.001, (double)c->dx * 0.001, (double)c->dz * 0.001);
  }
}

/* in the override: this machine's contacts the packets in hand (count c <= the frame) were sent before, added to the prediction: the velocity from then,
 * the position by what it has gone on since; the older ones dropped */
static void rx_apply(int pcb, uint32_t e, uint32_t rp, uint32_t count, uint32_t ncnt) {
  float sx = 0, sz = 0, px = 0, pz = 0;
  int w = 0;
  for (int k = 0; k < rx_n[pcb]; ++k) {
    rx_contact c = rx_list[pcb][k];
    int32_t since = (int32_t)(ncnt - c.f);
    int32_t sent_after = (int32_t)(count - c.f); /* (frames the packet in hand was sent after the contact: from the first, it carries the other machine's own reaction) */
    if (since > 240 || sent_after >= RX_BLEND) continue;
    rx_list[pcb][w++] = c;
    if (since < 0) continue;
    float wt = sent_after <= 0 ? 1.0f : 1.0f - (float)sent_after / (float)RX_BLEND; /* (handed over to the real one over a few frames, not at once) */
    sx += c.dx * wt, sz += c.dz * wt;
    px += c.dx * wt * (float)since * (1.0f / 60.0f), pz += c.dz * wt * (float)since * (1.0f / 60.0f);
  }
  rx_n[pcb] = w;
  (void)sx, (void)sz;
  /* the position only (the velocity the hit works from stays the packet's: handing it a sum of several frames' changes fed itself, each hit making the
   * next one harder, and one run's car spun up to hundreds of thousands of degrees), and what is added is capped */
  float len = sqrtf(px * px + pz * pz);
  if (len > RX_POS_MAX) px *= RX_POS_MAX / len, pz *= RX_POS_MAX / len;
  WF(e + LX_POS, MF(e + LX_POS) + px);
  WF(e + LX_POS + 8, MF(e + LX_POS + 8) + pz);
}

static void lx_override(void) {
  if (car_multi_sim()) return; /* local lockstep split-screen: packets are exact same-frame, no network lag compensation */
  uint32_t ncnt = M32(LX_NCNT);
  lx_hook_cnt = ncnt;
  for (int i = 0; i < CAR_LINK_MACHINES; ++i) {
    uint32_t e = LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i;
    int pcb = (int)M32(e + 0x284);
    if (pcb < 0 || pcb >= CAR_LINK_MACHINES || !VA(e + 0x290)[0]) continue;
    uint32_t rp = rc_link_rx + LINK_BUF * (uint32_t)pcb, count = M32(rp + LX_COUNT);
    float t = (float)(int32_t)(ncnt - count) * (1.0f / 60.0f);
    /* a packet from a machine whose frame counter is ahead of this one's (the clocks are only held to within a few frames of the host's, so two clients differ by that
     * and a jittery link swings it) has a negative age: its car is put back along its velocity, not left to Compensate's own estimate, which is metres out (a rival
     * that jumped back and forth, 4-way versus). MT3DX_NEGAGE=0 restores the old skip, for a comparison */
    static int neg_ok = -1;
    if (neg_ok < 0) neg_ok = getenv("MT3DX_NEGAGE") ? atoi(getenv("MT3DX_NEGAGE")) != 0 : 1;
    /* (up to a second old: past half a second Compensate was left to, and its car stood still then jumped a dozen metres when the packets came back after a stall) */
    if (!count || t > 1.0f || t < (neg_ok ? -0.25f : 0.0f)) {
      lx_skipped++;
      continue;
    }
    if (lx_ovr_n < 3 || (lx_ovr_n % 600) == 0) NETLOG("versus predict: override pcb %d count %u ncnt %u age %.1f ms: Compensate left %.0f %.0f %.0f, packet %.0f %.0f %.0f, vel %.0f %.0f %.0f\n", pcb, count, ncnt, (double)t * 1000.0, (double)MF(e + LX_POS), (double)MF(e + LX_POS + 4), (double)MF(e + LX_POS + 8), (double)MF(rp + LX_POS), (double)MF(rp + LX_POS + 4), (double)MF(rp + LX_POS + 8), (double)MF(rp + LX_VEL), (double)MF(rp + LX_VEL + 4), (double)MF(rp + LX_VEL + 8));
    lx_ovr_n++;
    { /* the position; a new packet after a gap (a stall, a lost run of them) puts the car where it really is, metres from where the last ones had it going: that is shown
       * as a car that jumps and comes back. So the position goes on from last step's, by the packet's velocity, and is drawn toward the packet's prediction by a fifth of what
       * is between them each step (a jump of a metre is gone in about a tenth of a second; past SM_SNAP, or a step that is not the next one, it is a teleport and not smoothed).
       * MT3DX_SMOOTH=0 turns it off, for a comparison. */
      static float sm_out[CAR_LINK_MACHINES][3];
      static uint32_t sm_cnt[CAR_LINK_MACHINES];
      static int sm_on = -1;
      if (sm_on < 0) sm_on = getenv("MT3DX_SMOOTH") ? atoi(getenv("MT3DX_SMOOTH")) != 0 : 1;
      float raw[3], out[3], err2 = 0.0f;
      const int next = sm_on && sm_cnt[pcb] == ncnt - 1u;
      for (int j = 0; j < 3; ++j) {
        const float v = MF(rp + LX_VEL + 4u * (uint32_t)j);
        const float ta = t > 0.25f ? 0.25f : t; /* (the acceleration is carried on for a quarter of a second at most: a stale packet's would run away) */
        raw[j] = MF(rp + LX_POS + 4u * (uint32_t)j) + v * t + MF(rp + LX_ACC + 4u * (uint32_t)j) * (0.5f * ta * ta + ta * (t - ta));
        const float cont = sm_out[pcb][j] + v * (1.0f / 60.0f); /* (where it would be had last step's gone on) */
        out[j] = next ? cont + 0.2f * (raw[j] - cont) : raw[j];
        err2 += (raw[j] - cont) * (raw[j] - cont);
      }
      const int snap = !next || err2 > 6000.0f * 6000.0f; /* (6 m) */
      for (int j = 0; j < 3; ++j) {
        if (snap) out[j] = raw[j];
        sm_out[pcb][j] = out[j];
        WF(e + LX_POS + 4u * (uint32_t)j, out[j]);
      }
      sm_cnt[pcb] = ncnt;
    }
    WF(e + 0x240u,MF(rp + 0x240u) + MF(rp + 0x244u) * t); /* (the odometer: the speed times it) */
    rx_apply(pcb, e, rp, count, ncnt);
    if (an_on && an_ok[pcb]) { /* the angles turned on by the packet's age at the rate they were turning */
      float age = (float)(int32_t)(ncnt - count);
      for (int j = 0; j < 3; ++j) {
        int16_t raw;
        memcpy(&raw, VA(rp + 0x210u + 2u * (uint32_t)j), 2);
        float adv = an_rate[pcb][j] * age * AN_DAMP;
        adv = adv > AN_MAX ? AN_MAX : adv < -AN_MAX ? -AN_MAX : adv;
        int16_t pred = (int16_t)(raw + (int)lroundf(adv));
        memcpy(VA(e + 0x210u + 2u * (uint32_t)j), &pred, 2);
      }
    }
  }
}

/* after the arcade frame: what Compensate made of each other machine, and what the packet it started from said */
static void lx_record(void) {
  if (car_multi_sim()) return;
  rx_detect();
  uint32_t ncnt = lx_hook_cnt;
  for (int i = 0; i < CAR_LINK_MACHINES; ++i) {
    uint32_t e = LX_PCB_ARRAY + LX_PCB_STEP * (uint32_t)i;
    int pcb = (int)M32(e + 0x284);
    if (pcb < 0 || pcb >= CAR_LINK_MACHINES || !VA(e + 0x290)[0]) continue;
    uint32_t rp = rc_link_rx + LINK_BUF * (uint32_t)pcb;
    uint32_t count = M32(rp + LX_COUNT);
    float t = (float)(int32_t)(ncnt - count) * (1.0f / 60.0f);
    if (t < -0.25f || t > 1.0f) {
      lx_dbg_skip[i]++;
      continue;
    }
    lx_dbg_rec++;
    lx_rec *r = &lx_ring[pcb][ncnt & 255];
    for (int j = 0; j < 3; ++j) {
      r->comp[j] = MF(e + LX_POS + 4u * (uint32_t)j);
      r->raw[j] = MF(rp + LX_POS + 4u * (uint32_t)j);
      r->lin[j] = r->raw[j] + (MF(rp + LX_VEL + 4u * (uint32_t)j) + 0.5f * MF(rp + LX_ACC + 4u * (uint32_t)j) * t) * t;
    }
    r->cnt = ncnt, r->ok = 1;
  }
  if (++lx_frames < 120) return;
  lx_frames = 0;
  if (lx_skipped) NETLOG("versus predict: %d machine-steps left to Compensate's own estimate (age under -0.25 s or over 1 s, or negative with MT3DX_NEGAGE=0) in the last 2 s\n", lx_skipped);
  lx_skipped = 0;
  for (int k = 0; k < CAR_LINK_MACHINES; ++k) {
    if (!lx_err[k].n) continue;
    double n = (double)lx_err[k].n;
    NETLOG("versus predict: pcb %d: position error against where it really was (%d samples, m): the game's compensation avg %.2f max %.2f, uncompensated %.2f, plain formula %.2f\n", k, lx_err[k].n,
            lx_err[k].comp / n, lx_err[k].comp_max, lx_err[k].raw / n, lx_err[k].lin / n);
    memset(&lx_err[k], 0, sizeof lx_err[k]);
  }
  for (int b = 0; b < 4; ++b) {
    if (!lx_bk[b].n) continue;
    static const char *const NAME[4] = { "0-5", "6-15", "16-30", "31-120" };
    NETLOG("versus predict: after a contact, frames %s: error avg %.2f max %.2f m (%d samples)\n", NAME[b], lx_bk[b].sum / (double)lx_bk[b].n, lx_bk[b].max, lx_bk[b].n);
    memset(&lx_bk[b], 0, sizeof lx_bk[b]);
  }
}

/* a contact the app has seen (its own change of velocity with a rival close): from here the scoring files the errors by the time since */
void car_link_contact(void) { lx_contact_cnt = M32(LX_NCNT); }

/* what a machine's own car does from one packet to the next: a jump past what its velocity gives (the car moved by the game, not by driving: a hit's
 * push out of the other car) and a turn of more than a few degrees in one frame; the first of them logged. */
static float sp_pos[CAR_LINK_MACHINES][3], sp_vel[CAR_LINK_MACHINES][3];
static uint32_t sp_cnt[CAR_LINK_MACHINES];
static int sp_ok[CAR_LINK_MACHINES], sp_logged, sp_trace_left, sp_traces, sp_cal;
static void sp_reset(void) {
  memset(sp_ok, 0, sizeof sp_ok);
  sp_logged = 0;
  sp_trace_left = sp_traces = sp_cal = 0;
  memset(an_ok, 0, sizeof an_ok);
  memset(an_rate, 0, sizeof an_rate);
}
#define AN_DEG (360.0f / 65536.0f)
static void sp_look(int pcb, const unsigned char *packet, uint32_t count) {
  if (car_multi_sim()) return;
  float pos[3], vel[3];
  int16_t e16[3];
  memcpy(pos, packet + LX_POS, sizeof pos);
  memcpy(vel, packet + LX_VEL, sizeof vel);
  memcpy(e16, packet + 0x210, sizeof e16); /* (CEuler: three 16-bit angles, 65536 to a turn, and the order after them) */
  double turn = 0;
  if (an_ok[pcb] && count > an_prev_cnt[pcb] && count - an_prev_cnt[pcb] <= 6) { /* the angles' rate, per frame, kept smoothed: the prediction of its turning */
    float dc = (float)(count - an_prev_cnt[pcb]);
    for (int j = 0; j < 3; ++j) {
      float d = (float)(int16_t)(e16[j] - an_prev[pcb][j]), r = d / dc;
      if (fabsf(d / dc) * AN_DEG > turn) turn = (double)fabsf(r) * AN_DEG;
      r = r > AN_RATE_MAX ? AN_RATE_MAX : r < -AN_RATE_MAX ? -AN_RATE_MAX : r;
      an_rate[pcb][j] = 0.5f * an_rate[pcb][j] + 0.5f * r;
    }
  }
  memcpy(an_prev[pcb], e16, sizeof e16), an_prev_cnt[pcb] = count, an_ok[pcb] = 1;
  if (sp_ok[pcb] && count == sp_cnt[pcb] + 1) {
    double jump = 0;
    for (int j = 0; j < 3; ++j) {
      double d = (double)pos[j] - (double)sp_pos[pcb][j] - (double)sp_vel[pcb][j] * (1.0 / 60.0);
      if (!isfinite(d)) d = 0.0;
      jump += d * d;
    }
    double jm = sqrt(jump) * 0.001;
    if (turn > 5.0 && count > 30 && sp_trace_left <= 0 && sp_traces < 3) sp_trace_left = 26, sp_traces++;
    if ((jm > 0.3 || turn > 6.0) && count > 30 && sp_logged < 60) {
      sp_logged++;
      int since = (int)(int32_t)(count - lx_contact_cnt);
      NETLOG("versus spike: pcb %d count %u: its own car jumped %.2f m past its velocity, turned %.1f deg in one frame (angles %.0f %.0f %.0f deg), %d frames after my last contact\n", pcb, count, jm, turn,
              (double)e16[0] * AN_DEG, (double)e16[1] * AN_DEG, (double)e16[2] * AN_DEG, lx_contact_cnt == 0xffffffffu ? -1 : since);
    }
  }
  if ((count % 90) == 0 && count > 120 && sp_cal < 16) { /* the angles against the velocity's heading: which of the three is the heading, and which way */
    float sp = sqrtf(vel[0] * vel[0] + vel[2] * vel[2]);
    if (sp > 15000.0f) {
      sp_cal++;
      NETLOG("versus calib: pcb %d count %u angles %.1f %.1f %.1f deg, vel %.0f %.0f %.0f, heading atan2(vx,vz) %.1f atan2(-vx,vz) %.1f deg\n", pcb, count, (double)e16[0] * AN_DEG, (double)e16[1] * AN_DEG, (double)e16[2] * AN_DEG,
              (double)vel[0], (double)vel[1], (double)vel[2], (double)atan2f(vel[0], vel[2]) * 57.29578, (double)atan2f(-vel[0], vel[2]) * 57.29578);
    }
  }
  if (sp_trace_left > 0) { /* the packets around a turn, whole: what the car was doing */
    sp_trace_left--;
    float acc[3], spd;
    memcpy(acc, packet + LX_ACC, sizeof acc);
    memcpy(&spd, packet + 0x244, 4);
    NETLOG("versus trace: pcb %d count %u pos %.0f %.0f %.0f vel %.0f %.0f %.0f acc %.0f %.0f %.0f angles %.1f %.1f %.1f deg speed %.0f\n", pcb, count, (double)pos[0], (double)pos[1], (double)pos[2], (double)vel[0], (double)vel[1],
            (double)vel[2], (double)acc[0], (double)acc[1], (double)acc[2], (double)e16[0] * AN_DEG, (double)e16[1] * AN_DEG, (double)e16[2] * AN_DEG, (double)spd);
  }
  memcpy(sp_pos[pcb], pos, sizeof pos), memcpy(sp_vel[pcb], vel, sizeof vel);
  sp_cnt[pcb] = count, sp_ok[pcb] = 1;
}

/* a new packet from machine pcb: where that machine really was at its frame `count`, against what this machine had for it then */
static void lx_arrived(int pcb, const unsigned char *packet) {
  uint32_t count;
  float truth[3];
  memcpy(&count, packet + LX_COUNT, 4);
  if (count == lx_last[pcb]) return;
  lx_last[pcb] = count;
  lx_dbg_arr++;
  sp_look(pcb, packet, count);
  memcpy(truth, packet + LX_POS, sizeof truth);
  const lx_rec *r = &lx_ring[pcb][count & 255];
  if (!r->ok || r->cnt != count) return;
  lx_dbg_match++;
  double e[3] = { 0, 0, 0 };
  for (int j = 0; j < 3; ++j) {
    double a = r->comp[j] - truth[j], b = r->raw[j] - truth[j], c = r->lin[j] - truth[j];
    e[0] += a * a, e[1] += b * b, e[2] += c * c;
  }
  double ec = sqrt(e[0]) * 0.001; /* (the packet's positions are in millimetres) */
  lx_err[pcb].comp += ec, lx_err[pcb].raw += sqrt(e[1]) * 0.001, lx_err[pcb].lin += sqrt(e[2]) * 0.001;
  if (ec > lx_err[pcb].comp_max) lx_err[pcb].comp_max = ec;
  {
    int since = (int)(int32_t)(count - lx_contact_cnt);
    if (lx_contact_cnt != 0xffffffffu && since >= 0 && since < 120) {
      int b = since < 6 ? 0 : since < 16 ? 1 : since < 31 ? 2 : 3;
      lx_bk[b].sum += ec, lx_bk[b].n++;
      if (ec > lx_bk[b].max) lx_bk[b].max = ec;
    }
  }
  lx_err[pcb].n++;
}

/* A rival's packet that cannot be a car's (a modded or broken game, a damaged packet): its place, speed or acceleration not a number or off any
 * course, or the car further from its last packet than any car goes in the frames between. Dropped (the car keeps its last good packet; a jump that
 * lasts is taken from its second packet on, so a real one is not lost), and counted in the log. */
#define LINK_FAR_MM 1.0e8f   /* (100 km from the map's origin) */
#define LINK_STEP_MM 4000.0f /* (a frame's move: 864 km/h) */
static struct {
  float pos[3];
  uint32_t count;
  int has, dropped;
} link_chk[CAR_LINK_MACHINES];
static int link_plausible(int pcb, const unsigned char *packet) {
  float v[9];
  uint32_t count;
  memcpy(v, packet + LX_POS, 12), memcpy(v + 3, packet + LX_VEL, 12), memcpy(v + 6, packet + LX_ACC, 12), memcpy(&count, packet + LX_COUNT, 4);
  const char *why = NULL;
  for (int i = 0; i < 9 && !why; ++i)
    if (!isfinite(v[i]) || fabsf(v[i]) > LINK_FAR_MM) why = i < 3 ? "its place" : i < 6 ? "its speed" : "its acceleration";
  if (getenv("MT3DX_VSBADPKT_IN") && (count % 97u) == 0u) why = "a test's"; /* (test: one in 97 taken as bad) */
  if (!why && link_chk[pcb].has) {
    const uint32_t d = count - link_chk[pcb].count;
    if (d > 0 && d < 600) {
      const float dx = v[0] - link_chk[pcb].pos[0], dy = v[1] - link_chk[pcb].pos[1], dz = v[2] - link_chk[pcb].pos[2];
      if (sqrtf(dx * dx + dy * dy + dz * dz) > LINK_STEP_MM * (float)d) why = "its jump";
    }
  }
  if (!why || !strcmp(why, "its jump")) { /* (a jump: the next packet is measured from it) */
    memcpy(link_chk[pcb].pos, v, 12), link_chk[pcb].count = count, link_chk[pcb].has = 1;
  }
  if (!why) return 1;
  if (++link_chk[pcb].dropped <= 5 || link_chk[pcb].dropped % 300 == 0)
    fprintf(stderr, "versus: machine %d's packet dropped: %s does not add up (%d so far)\n", pcb, why, link_chk[pcb].dropped);
  return 0;
}

void car_link_deliver(int pcb, const unsigned char *packet, int len) {
  if (P.big && rc_link_rx && len >= CAR_LINK_PACKET) {
    big_deliver(pcb, packet);
    return;
  }
  if (!rc_link_rx || pcb < 0 || pcb >= CAR_LINK_MACHINES || len < CAR_LINK_PACKET || (link_gone >> pcb & 1u)) return;
  if (!link_plausible(pcb, packet)) return;
  lx_arrived(pcb, packet);
  memcpy(VA(rc_link_rx + LINK_BUF * (uint32_t)pcb), packet, CAR_LINK_PACKET);
}

/* clCarDispManager::setupOtherCar: a traffic car comes on the road; its model */
static int on_other_setup(uint32_t slot, uint32_t type) {
  int i = (int)slot - TRAFFIC_SLOT0;
  if (i >= 0 && i < CAR_TRAFFIC) P.traffic_model[i] = type - TRAFFIC_TYPE0 < 4 ? TRAFFIC_MODEL[type - TRAFFIC_TYPE0] : 0;
  return 1;
}

/* clCarDispManager::setupOnComerCar(id, ECarType): a car comes into the oncoming lane (yt::COnComerManager::Drive, which does not look at the answer).
 * Its model as the arcade picks it: 0x2c the KZH100G, 0x2d the truck, 0x2a the RC2, the rest the NZE121 (0x8950184; clOnComerCarManager's models in
 * that order, data/othercar/LOD_*, the traffic's own) */
/* the oncoming cars' headlights (nsCarDispManager::clOnComerCarManager::update 0x89778d0, setupOnComerCar 0x8950184): set up at size 0, they
 * grow 3.2 / 8 a frame for 8 frames, then follow the player's distance: d / 600 kept to 1 .. 3.2 */
static struct { int state, count; float s; } ONC_LAMP[CAR_ONCOMER];

static int on_oncomer_setup(uint32_t id, uint32_t type) {
  if (id < CAR_ONCOMER) {
    P.oncomer_model[id] = type == 0x2cu ? CAR_TRAFFIC_KZH100G : type == 0x2du ? CAR_TRAFFIC_TRUCK : type == 0x2au ? CAR_TRAFFIC_RC2 : CAR_TRAFFIC_NZE121;
    ONC_LAMP[id].state = ONC_LAMP[id].count = 0, ONC_LAMP[id].s = 0.0f;
  }
  return 1;
}

static float oncomer_lamp(uint32_t id, float dist) {
  const float MAX = 3.2f;
  if (ONC_LAMP[id].state == 0) {
    ONC_LAMP[id].s += MAX / 8.0f;
    if (ONC_LAMP[id].s > MAX) ONC_LAMP[id].s = MAX;
    if (++ONC_LAMP[id].count >= 8) ONC_LAMP[id].s = MAX, ONC_LAMP[id].state = 1;
  } else {
    const float s = dist / 600.0f;
    ONC_LAMP[id].s = s > MAX ? MAX : s < 1.0f ? 1.0f : s;
  }
  return ONC_LAMP[id].s;
}

static void first_frame(car_state *c);
static int phys_have; /* read_phys has a last frame's velocity to work from */

/* The gear the player was in when a race that is running went back to a countdown (a cutscene of a story or 10-in-a-row race that ends in a rolling start again: the arcade's
 * transmission goes back to SetFirst's gear, 2nd, and the driver's gear was lost: 4th became 2nd after the scene, issue 41). Kept from the last running step and put back in
 * the engine (and the manual's lever) for as long as the countdown runs. */
static struct { int running, keep, active, orig, forced; float spd; } GK; /* (spd: the speed of the last running step; orig: the engine's own gear when the keeping began, forced: it has been written over) */
/* A story select's second race starts as a new race after its movie (car_start twice), but the driver is still the one who was in the first race's gear (issue 41,
 * chapter 15: 4th before the scene, 2nd after): the gear the first race ended in, held through the second one's countdown like GK's. 0 none. */
static int CARRY, CARRY_LIVE; /* (live: a race has started since it was kept: the first one's last steps do not use it up) */
void car_carry_gear(int on) { CARRY = on && GK.keep >= 1 ? GK.keep : 0; }

int car_start(car_state *c, int course, int manual, const car_spec *spec) {
  /* a fresh arcade memory image per race, like a fresh boot of CSeq::Init */
  P.ready = 0;
#ifndef FURA_LITE
  memset(&P.og, 0, sizeof P.og);
#endif
  cmapphys_detach(); /* (a custom map's overrides are for its own machine: car_skip_countdown attaches them again) */
  if (P.tg) P.n_rival = 0, P.tg = 0; /* (the ghost was rival 0) */
  rc_record = 0, rc_run_in = NULL, rc_run_in_len = 0;
  phys_have = 0;
  memset(&GK, 0, sizeof GK);
  memset(&RH, 0, sizeof RH);
  CARRY_LIVE = CARRY != 0;
  if (CARRY) GK.keep = CARRY, GK.active = 1;
  if (course < 0|| course >= CAR_COURSES || rc_load_image(P.image) != 0) return -1;
  P.course = course;
  P.manual = manual != 0;
  P.spec = spec ? *spec : CAR_SPEC_FD3S;
  P.top_lever = P.spec.gears - 1;
  memset(P.traffic_model, 0, sizeof P.traffic_model);
  rc_reset_heap();
  /* the 10-in-a-row's rivals' car types: the arcade's table by character (GetTenFightCarType, 0x9778fc0), as the port knows them (tendb.py: the
   * export build's Shima still says the Gemballa 964, whose car data it lacks: the rival was never made and the race ended at the start) */
  for (int i = 0; i < P.n_ten; ++i)
    if (P.ten[i].character >= 0 && P.ten[i].character < 32) W32(RCA(9778fc0) + 4u * (uint32_t)P.ten[i].character, P.ten[i].type);
  rc_on_hook = on_hook;
  rc_on_other_setup = on_other_setup;
  rc_on_oncomer_setup = on_oncomer_setup;
  /* a time attack with the traffic on, as with the arcade's hidden button held at the course select */
  uint32_t cfg = rc_alloc(0x200);
  W32(cfg + CFG_CAR, P.spec.type);
  W32(cfg + CFG_POWER, (uint32_t)P.spec.power);
  W32(cfg + CFG_HANDLING, (uint32_t)P.spec.handling);
  W32(cfg + CFG_TRANS, P.manual ? TRANS_MT : TRANS_AT);
  W32(cfg + CFG_STAGE, COURSES[course].stage);
  W32(cfg + CFG_AREA, COURSES[course].area);
  WF(cfg + CFG_DIST, COURSES[course].dist);
  WF(cfg + CFG_GOAL, COURSES[course].dist + (COURSES[course].len > 0.0f ? COURSES[course].len : MF(TA_LENGTHS + 8 * (COURSES[course].stage - TA_STAGE0) + 4)));
  if (getenv("MT3DX_TA_START")) { /* test: MT3DX_TA_START=<area>,<mm>: the time attack starts there (where a road runs, how long an area is) */
    unsigned a = 0;
    float dmm = 0;
    if (sscanf(getenv("MT3DX_TA_START"), "%u,%f", &a, &dmm) == 2) {
      W32(cfg + CFG_AREA, a), WF(cfg + CFG_DIST, dmm), WF(cfg + CFG_GOAL, dmm + 2000000.0f);
      fprintf(stderr, "ta start test: area %u at %.0f mm\n", a, (double)dmm);
    }
  }
#ifdef WMMT_EGL
  if (getenv("WMMT_TA_GOAL")) /* test: the goal this many m from the start */
    WF(cfg + CFG_GOAL, COURSES[course].dist + 1000.0f * (float)atof(getenv("WMMT_TA_GOAL")));
#endif
  W32(cfg + CFG_MODE, MODE_TIME_ATTACK);
  /* the time attack's traffic: off, as the arcade's (clThread_6_2_CourseSelect::run 0x8739b29:
   * setTaOtherCar(1) only with a hidden button, input bit 0x40, held as the course is decided), on with the course select's TRAFFIC key (car_set_ta_traffic) */
  W32(cfg + CFG_TA_TRAFFIC, P.ta_traffic ? 1u : 0u);
  if (P.custom_route_on) {
    W32(cfg + CFG_AREA, (uint32_t)P.custom_area);
    WF(cfg + CFG_DIST, P.custom_start_m * 1000.0f);
    WF(cfg + CFG_GOAL, (P.custom_start_m + P.custom_len_m) * 1000.0f);
    W32(cfg + CFG_TA_TRAFFIC, P.custom_traffic ? 1u : 0u);
    P.custom_route_on = 0;
    P.route_fix = 1;
  } else if (P.freeroam_unchained) {
    WF(cfg + CFG_GOAL, MF(cfg + CFG_DIST) + 1.0e9f);
  }
  if (P.has_rival) { /* the story mode's race against its rivals */
    W32(cfg + CFG_MODE, MODE_STORY);
    W32(cfg + CFG_LEVEL, (uint32_t)P.rival[0].level);
    W32(cfg + CFG_LOSSES, (uint32_t)P.rival[0].losses);
    /* the save is the card: with one, a car tuned 1 step or less meets the exhibition
     * characters' easy settings from series 36 on (CSeq::Init) */
    W8(cfg + CFG_CARD, 1u);
    W32(cfg + CFG_RIVALS, (uint32_t)P.n_rival);
    for (int i = 0; i < P.n_rival; ++i) {
      W32(cfg + CFG_RIVAL_CHAR + 4 * (uint32_t)i, (uint32_t)P.rival[i].character);
      W32(cfg + CFG_RIVAL_CAR + 4 * (uint32_t)i, P.rival[i].type);
    }
    W32(cfg + CFG_SERIES, (uint32_t)P.rival[0].series);
    /* the series' own start and goal, as the story's menus set them (GetConfigRaceField_Story:
     * the SConfigRaceField is the first 6 words of the series' config) */
    uint32_t field = rc_alloc(0x40);
    call(f_899b378, 4, field, STORY_CONFIG, 0u, (uint32_t)P.rival[0].series);
    for (int i = 0; i < 6; ++i) W32(cfg + RACE_FIELD + 4 * i, M32(field + 4 * i));
    if (getenv("MT3DX_STORY_KM")) WF(cfg + CFG_GOAL, MF(cfg + CFG_DIST) + 1000000.0f * (float)atof(getenv("MT3DX_STORY_KM"))); /* test: a story race of this many km */
    fprintf(stderr, "story series %d (loop %d, lost %d): stage %u area %u dist %.0f goal %.0f\n", P.rival[0].series,
            P.rival[0].level, P.rival[0].losses, M32(cfg + CFG_STAGE),
            M32(cfg + CFG_AREA), MF(cfg + CFG_DIST), MF(cfg + CFG_GOAL));
  }
  rc_link_tx = rc_link_rx = 0;
  rc_on_link_receive = rc_on_link_send = NULL;
  if (!P.vs_on) P.big = 0;
  if (P.vs_on) { /* a versus (clRaceThread::initJoin) */
    W32(cfg + CFG_MODE, MODE_BATTLE);
    W32(cfg + CFG_TA_TRAFFIC, 0u); /* (the battle mode's traffic is its own: GetpOtherDisposalConfig's by the cars' power and handling) */
    uint32_t field = rc_alloc(0x40), eramp = M32(M32(JOIN_RAMPS + 4u * (uint32_t)P.vs_ramp) + 8);
    call(f_8992604, 2, field, eramp);
    for (int i = 0; i < 6; ++i) W32(cfg + RACE_FIELD + 4 * i, M32(field + 4 * i));
    WF(cfg + CFG_GOAL, MF(cfg + CFG_DIST) + P.vs_km * 1000000.0f);
    W8(cfg + CFG_LINK_NO_BAND, go_all_out ? 1u : 0u);
    if (go_all_out) fprintf(stderr, "versus: GO ALL OUT, no boost for the car behind\n");
    /* the places: PCB ids in order (initJoin's from the join list), or car_versus_grid's */
    const unsigned char *grid = P.vs_grid;
    int place = 0;
    for (int i = 0; i < P.vs_n; ++i) place += grid[P.vs[i].pcb] < grid[P.vs_pcb];
    W32(cfg + CFG_LINK_PLACE, (uint32_t)place);
    W32(cfg + CFG_LINK_OTHERS, (uint32_t)P.vs_n);
    for (int i = 0; i < P.vs_n && i < CAR_RIVALS; ++i) {
      int pl = grid[P.vs[i].pcb] > grid[P.vs_pcb];
      for (int j = 0; j < P.vs_n; ++j) pl += grid[P.vs[j].pcb] < grid[P.vs[i].pcb];
      W32(cfg + CFG_LINK_PCB + 4u * (uint32_t)i, (uint32_t)P.vs[i].pcb);
      W32(cfg + CFG_LINK_OTHER_PLACE + 4u * (uint32_t)i, (uint32_t)pl);
      W32(cfg + CFG_LINK_CAR + 4u * (uint32_t)i, P.vs[i].type);
      W32(cfg + CFG_LINK_POWER + 4u * (uint32_t)i, (uint32_t)P.vs[i].power);
      W32(cfg + CFG_LINK_HANDLING + 4u * (uint32_t)i, (uint32_t)P.vs[i].handling);
    }
    W32(cfg + CFG_LINK_RANDOM, P.vs_seed);
    rc_link_pcb = P.big ? 0u : (uint32_t)P.vs_pcb;
    if (P.big) big_prepare(cfg);
    rc_link_tx = rc_alloc(LINK_BUF);
    rc_link_rx = rc_alloc(LINK_BUF * CAR_LINK_MACHINES);
    memset(link_chk, 0, sizeof link_chk);
    rc_on_link_receive = link_receive;
    rc_on_link_send = link_send;
    fprintf(stderr, "versus pcb %d place %d others %d ramp %d (ERamp %u): stage %u area %u dist %.0f goal %.0f, power %d handling %d\n", P.vs_pcb, place,
            P.vs_n, P.vs_ramp, eramp, M32(cfg + CFG_STAGE), M32(cfg + CFG_AREA), MF(cfg + CFG_DIST), MF(cfg + CFG_GOAL), P.spec.power, P.spec.handling);
  }
  if (P.ten_stage) { /* the 10-in-a-row (clRaceThread::initTen): its level and course's start */
    W32(cfg + CFG_MODE, MODE_TEN_FIGHT);
    W32(cfg + CFG_TA_TRAFFIC, 0u);
    W32(cfg + CFG_TEN_LEVEL, (uint32_t)P.ten_level);
    uint32_t field = rc_alloc(0x40);
    call(f_89923e4, 3, field, (uint32_t)P.ten_stage, (uint32_t)P.ten_level);
    for (int i = 0; i < 6; ++i) W32(cfg + RACE_FIELD + 4 * i, M32(field + 4 * i));
    fprintf(stderr, "ten stage %d level %d: area %u dist %.0f goal %.0f\n", P.ten_stage, P.ten_level, M32(cfg + CFG_AREA),
            MF(cfg + CFG_DIST), MF(cfg + CFG_GOAL));
  }
  if (P.tg_set) { /* a ghost battle (clRaceThread::initTarget) */
    const car_ghost *g = &P.ghost;
    P.tg_set = 0, P.tg = 1, P.tg_saved = 0, P.tg_over = 0;
    P.has_rival = 0, P.n_rival = 1; /* (rival 0 is the ghost for the hooks and read_rival; not the story's) */
    memset(&P.rival[0], 0, sizeof P.rival[0]);
    P.rival[0].type = g->type, P.rival[0].spokes = g->spokes;
    memcpy(P.rival[0].tyres, g->tyres, sizeof P.rival[0].tyres);
    W32(cfg + CFG_MODE, MODE_TARGET);
    W32(cfg + CFG_TA_TRAFFIC, 0u);
    W32(cfg + CFG_RIVALS, 0u);
    W8(cfg + CFG_CARD, 1u);
    uint32_t field = rc_alloc(0x40), in = rc_alloc(64), out = rc_alloc(64);
    call(f_89924c8, 4, field, (uint32_t)g->ramp, fbits(g->rate), g->tutorial ? 1u : 0u);
    for (int i = 0; i < 6; ++i) W32(cfg + RACE_FIELD + 4 * i, M32(field + 4 * i));
#ifdef WMMT_EGL
    if (getenv("WMMT_GHOST_KM")) WF(cfg + CFG_GOAL, MF(cfg + CFG_DIST) + 1000000.0f * (float)atof(getenv("WMMT_GHOST_KM"))); /* test: a race of this many km */
#endif
    strcpy((char *)VA(in), RC_RUN_IN), strcpy((char *)VA(out), RC_RUN_OUT);
    W32(cfg + CFG_TG_CAR, g->type);
    W32(cfg + CFG_TG_POWER, (uint32_t)g->power);
    W32(cfg + CFG_TG_HANDLING, (uint32_t)g->handling);
    W32(cfg + CFG_TG_HOURS, (uint32_t)g->crown_hours);
    W32(cfg + CFG_TG_RUN, g->run && g->run_len ? in : 0u);
    W8(cfg + CFG_TG_CROWN, g->crown ? 1u : 0u);
    W8(cfg + CFG_TG_TUTORIAL, g->tutorial ? 1u : 0u);
    W32(cfg + CFG_TG_RECORD_TO, out);
    W8(cfg + CFG_TG_RECORD, 1u);
    rc_run_in = g->run, rc_run_in_len = g->run ? g->run_len : 0;
    rc_run_out_len = 0;
    rc_record = 1;
    fprintf(stderr, "ghost battle: ramp %d route %.4f, car type %u tune %d %d%s%s%s: stage %u area %u dist %.0f goal %.0f\n", g->ramp, (double)g->rate, g->type, g->power,
            g->handling, g->run ? "" : ", no run", g->crown ? ", crown" : "", g->tutorial ? ", tutorial" : "", M32(cfg + CFG_STAGE), M32(cfg + CFG_AREA), (double)MF(cfg + CFG_DIST), (double)MF(cfg + CFG_GOAL));
  }
  if (P.vs_on) vs_traffic_setup();
  /* a time attack's run recorded as a ghost battle's is (for the online ranking's ghosts): CSeq::Init makes the player's yt::CSampler only in the modes
   * 0x305 has a bit for (0x898cf0b; time attack is 6), so it is made here as Init's code after 0x898d.. makes it (the Export build's 0x898f1ad..0x898f2fa);
   * CSeq::Exec samples into any sampler there while [0x9802964] (CFG_TG_RECORD's) says so, whatever the mode */
  uint32_t ta_out = 0;
  P.ta_rec = 0;
  if (M32(cfg + CFG_MODE) == MODE_TIME_ATTACK && !P.vs_on && !getenv("MT3DX_TA_NOREC")) {
    ta_out = rc_alloc(64);
    strcpy((char *)VA(ta_out), RC_RUN_OUT);
    W32(cfg + CFG_TG_RECORD_TO, ta_out);
    W8(cfg + CFG_TG_RECORD, 1u);
    rc_run_out_len = 0;
    rc_record = 1;
    P.ta_rec = 1, P.tg_saved = 0;
  }
  call(f_89878c4, 1, cfg);
  if (P.vs_on && P.big) big_cars();
  if (P.ta_rec) {
    uint32_t s = rc_alloc(0x64);
    for (uint32_t i = 0; i < 0x64; i += 4) W32(s + i, 0u);
    W32(s + 0x44 + 8, 4u);
    W32(SAMPLER_PTR, s);
    call(f_89e12d4, 2, s, ta_out);
    W32(s + 0x28, 3u), W8(s + 0x30, 0u), W32(s + 0x2c, 0u), W32(s + 0x24, 3u);
    call(f_89e66ec, 1, s + 0x34);
    call(f_89e1130, 4, s, M32(RCA(9438fa0)), 3u, 1u); /* (the sampling step Init gives outside a ghost battle's modes) */
    call(f_89e03e0, 3, s, M32(cfg + 0x1c), 0u);
    fprintf(stderr, "time attack: the run is recorded (stage %u)\n", M32(cfg + 0x1c));
  }
  rc_run_in = NULL, rc_run_in_len = 0; /* (read whole by CSeq::Init) */
  if (P.vs_on && MF(TRAFFIC_PLACES) == 900.0f) WF(TRAFFIC_PLACES, 450.0f);
  P.vs_race = P.vs_on ? P.vs_n : 0;
  vs_time_km = P.vs_on ? P.vs_km : 0.0f;
  P.vs_on = 0; /* car_set_versus is for this race only */
  call(f_89a2584, 1, fbits(1.0f / 60.0f));
  call(f_89a2548, 1, fbits(1.0f));
  /* the time attack starts rolling (GetSeqStartOfs_Mc): CState's countdown (Prep_CountDown,
   * 4 s) has the pilot drive, then the race runs with the car in the player's hands */
  P.m = M32(MACHINE_PTR);
  P.gen = M32(OTHER_GEN_PTR);
  if (P.freeroam_unchained && P.roam_no_traffic && P.gen) {
    /* Open Roam's TRAFFIC OFF: COtherGen with no cars (its count, +0xb8: Init makes it the slots it may fill). DriveLife then finds no
     * free slot to put a car in, and every loop over them (the sweep, the hits, the display, the sounds) is over none */
    W32(P.gen + 0xb8u, 0u);
    fprintf(stderr, "open roam: traffic off\n");
  }
  P.gin = rc_alloc(0x40);
  P.gin_ptr = rc_alloc(4);
  W32(P.gin_ptr, P.gin);
  P.disp = rc_alloc(0x260);
  P.eff = rc_alloc(0x100);
  P.cam = rc_alloc(0x100);
  P.mirror = rc_alloc(0x100);
  P.jct = rc_alloc(8);
  P.info_race = rc_alloc(0x40);
  P.info_map = rc_alloc(0x20);
  P.info_sign = rc_alloc(8);
  P.info_jct = rc_alloc(0x20);
  P.jct_line = rc_alloc(0x30);
  P.jct_prev = 0;
  memset(P.jct_saved, 0, sizeof P.jct_saved);
  P.lines = rc_alloc(48);
  P.ten_line = rc_alloc(24);
  P.title_log = rc_alloc(CAR_TITLE_LOG);
  P.info_story = rc_alloc(0x40);
  P.info_ten = rc_alloc(0xa0);
  P.info_tg = rc_alloc(0x20);
  P.result = rc_alloc(0x40);
  P.first_pt = rc_alloc(0x20);
  P.lab_hb_n = 0;
  P.lab_hb_pool = rc_alloc(64u * 0x48u);
  P.lab_orig_yaw_inv_i = 0.0f;
  P.ready = 1;
  cmapphys_roam(P.freeroam_unchained ? P.m : 0u); /* Open Roam: no reverse limit (a custom map's own handler replaces it) */
  first_frame(c);
  return 0;
}

/* clCarDisp::update: tyre nodes +0x8c..+0x98 (FL, FR, RL, RR) take SInfoCarDisp +0x188, +0x148,
 * +0x208, +0x1c8; their spin nodes +0x9c..+0xa8 a turn about x by +0x248..+0x254 */
static void read_tyres(float tyre[4][16], float rot[4]) {
  static const uint32_t at[4] = { 0x188, 0x148, 0x208, 0x1c8 };
  for (int k = 0; k < 4; ++k) {
    memcpy(tyre[k], VA(P.disp + at[k]), sizeof tyre[k]);
    rot[k] = MF(P.disp + 0x248 + 4 * (uint32_t)k);
  }
}

/* a point (w = 1) or a direction (w = 0) from where the machine is (body ob) to where it is shown (body nb): rigid bodies,
 * column-major with the translation at 12..14 */
static void body_carry(const float *ob, const float *nb, const float *p, float w, float *out) {
  float d[3] = { p[0] - ob[12] * w, p[1] - ob[13] * w, p[2] - ob[14] * w };
  float l[3] = { ob[0] * d[0] + ob[1] * d[1] + ob[2] * d[2], ob[4] * d[0] + ob[5] * d[1] + ob[6] * d[2], ob[8] * d[0] + ob[9] * d[1] + ob[10] * d[2] };
  for (int j = 0; j < 3; ++j) out[j] = nb[j] * l[0] + nb[4 + j] * l[1] + nb[8 + j] * l[2] + nb[12 + j] * w;
}

/* the effects read off the machine (its wheels for the tyre marks, the smoke's emitters, its velocity), moved with it from
 * where it runs to where it is shown (the classic custom-map projection: the hidden course to the map) */
static void effect_to_map(car_effect *e, const float *ob, const float *nb) {
  for (int k = 0; k < 4; ++k)
    for (int col = 0; col < 4; ++col) {
      float o[3];
      body_carry(ob, nb, e->wheel[k] + 4 * col, col == 3 ? 1.0f : 0.0f, o);
      memcpy(e->wheel[k] + 4 * col, o, sizeof o);
    }
  for (int j = 0; j < 2; ++j) {
    float o[3];
    body_carry(ob, nb, e->smoke_at[j], 1.0f, o);
    memcpy(e->smoke_at[j], o, sizeof o);
  }
  float v[3];
  body_carry(ob, nb, e->vel, 0.0f, v);
  memcpy(e->vel, v, sizeof v);
}

static void read_effect(car_effect *e) {
  e->spark = MF(P.eff + 0x68);
  memcpy(e->at, VA(P.eff + 0x6c), sizeof e->at);
  memcpy(e->dir, VA(P.eff + 0x78), sizeof e->dir);
  for (uint32_t k = 0; k < 4; ++k) {
    e->track[k] = MF(P.eff + 0x40 + 4 * k);
    memcpy(e->wheel[k], VA(P.disp + 0x44 + 0x40 * k), sizeof e->wheel[k]);
  }
  e->backfire = M8(P.eff + 0x84) != 0;
  float vx = MF(P.eff + 0x30), vy = MF(P.eff + 0x34), vz = MF(P.eff + 0x38);
  e->speed = sqrtf(vx * vx + vy * vy + vz * vz);
  memcpy(e->smoke_at[0], VA(P.eff + 0x18), sizeof e->smoke_at[0]);
  memcpy(e->smoke_at[1], VA(P.eff + 0x24), sizeof e->smoke_at[1]);
  e->smoke_k[0] = MF(P.eff + 0x50), e->smoke_k[1] = MF(P.eff + 0x54);
  e->vel[0] = vx, e->vel[1] = vy, e->vel[2] = vz;
}

/* yt::CInfoSEMc (car.h car_se) */
static void read_se(car_se *s) {
  uint32_t se = P.m + 0xb88u;
  s->turbo = M8(se + 0x1c) != 0;
  s->turbin_vol = MF(se + 0x74), s->turbin_hz = (float)(int32_t)M32(se + 0x78);
  s->air_vol = MF(se + 0x7c), s->air_hz = (float)(int32_t)M32(se + 0x80);
  s->valb = M8(se + 0xa8) != 0, s->valb_vol = MF(se + 0xac);
  s->backfire = M8(se + 0xb0) != 0, s->backfire_vol = MF(se + 0xb4), s->backfire_hz = (float)(int32_t)M32(se + 0xb8);
  s->gyap = M8(se + 0xbc) != 0, s->gyap_vol = MF(se + 0xc0), s->gyap_hz = (float)(int32_t)M32(se + 0xc4);
  s->rev = M8(se + 0x1d) != 0, s->rev_vol = MF(se + 0x84);
  s->brake_vol = MF(se + 0x88), s->brake_hz = (float)(int32_t)M32(se + 0x8c);
  static const uint32_t HIT[4] = { 0xc8, 0xd8, 0xe4, 0xf0 };
  for (int k = 0; k < 4; ++k)
    s->hit[k] = M8(se + HIT[k]) != 0, s->hit_vol[k] = MF(se + HIT[k] + 4), s->hit_hz[k] = (float)(int32_t)M32(se + HIT[k] + 8);
  s->hit_kind = (int)M32(se + 0xd4);
  /* the tyres' squeal and the wall's scrape as Mc_Req hands them on (SNDVolumeSlip +0x90 / SNDFrequencySlip +0x94, SNDVolumeWall +0x98 /
   * SNDFrequencyWall +0x9c) */
  s->slip_vol = MF(se + 0x90), s->slip_hz = (float)(int32_t)M32(se + 0x94);
  s->wall_vol = MF(se + 0x98), s->wall_hz = (float)(int32_t)M32(se + 0x9c);
  /* which turbine and brake loops the car has: CSeq::Init's call of yt::CSE::Mc_Load (0x898ed34, a stub here) with the race setting's
   * (*0x9813968) +8 and +0xc, each at least 4 unless its +0x19 is set; nsAudio::clAudio::initializeLoop takes the turbine from its table
   * 0x931dcc8 (0..3 turbin1, 4..6 turbin2, 7..10 turbin3) and the brake from 0x931dde0 (0..8 brake1, 9..10 brake2), 11 and over as 10 */
  s->loop_b = s->loop_c = -1;
  const uint32_t rs = M32(0x9813968u);
  if (rs) {
    int b = (int32_t)M32(rs + 8), c = (int32_t)M32(rs + 0xc);
    if (!M8(rs + 0x19)) b = b > 3 ? b : 4, c = c > 3 ? c : 4;
    s->loop_b = b < 0 ? 0 : b > 10 ? 10 : b;
    s->loop_c = c < 0 ? 0 : c > 10 ? 10 : c;
  }
}

static void read_body(car_state *c) {
  call(f_89b45d0, 2, P.m, P.disp);
  /* igMatrix44f is row-major with the translation in the last row: the same
   * memory layout as a GL column-major matrix. Units are already display units. */
  memcpy(c->body, VA(P.disp + 4), sizeof c->body);
  read_tyres(c->tyre, c->tyre_rot);
  c->brake = M8(P.disp + 0x144);
  c->spot = M8(P.disp + 0x146) == 1;
  call(f_89b410c, 2, P.m, P.eff);
  read_effect(&c->effect);
  const float *M = c->body;
  c->pos[0] = M[12];
  c->pos[1] = M[13];
  c->pos[2] = M[14];
  c->yaw = atan2f(M[8], M[10]);
  c->pitch = asinf(fmaxf(-1.0f, fminf(1.0f, M[9])));
  c->roll = atan2f(M[1], M[5]);
}

/* SInfoCarCamera: igMatrix44f view (world -> camera; row-major with the translation
 * last, so GL column-major as it stands), horizontal fov at +0x40, near plane at +0x44,
 * the radial blur at +0x48 (clRaceThread::yield hands it to clGraphicFrame::setBlur).
 * clRaceThread::race takes CSeq::GetInfoCarCamera's: CMachine's with the play view and true
 * (the camera sways with the car, CCamSway, so once per arcade frame), but in the
 * 10-in-a-row while a rival comes on (play state 1) CSeqCamTen's, which shows it arriving,
 * and once a story or 10-in-a-row race reaches its goal (state 8) CSeqCamGoal's. */
/* CAMERA SHAKE below full: the camera's place and axes in the car's own frame (turned by its yaw, so a corner is not a shake) are smoothed over about a fifth of a second and
 * blended with the arcade's own by the setting, which takes the shake of speed, rough road and kerbs out and keeps the camera's slower moves. Full leaves the view untouched. */
static int shake_tenths = 10;
static struct {
  int on, view;
  float off[3], ax[3][3]; /* the smoothed offset of the camera from the car, and its three axes (view matrix rows), in the car's frame */
} SK;

void car_shake(int tenths) { shake_tenths = tenths < 0 ? 0 : tenths > 10 ? 10 : tenths; }
static int shake_slow, slow_rej, slow_warm, far_n, init_n, init_wait; /* (init_wait: the steps the arcade's camera has gone on moving since the cut, see shake_filter) */
static float init_off[12][3], init_ax[12][3][3]; /* the samples a first-person lock's rest place is made of (the median of 12) */
#define FAR_CUT 180 /* steps a far camera stays far before it is taken for a cut (3 s) */ /* (the first-person lock: samples left out in a row, and steps since its rest place was set) */
void car_shake_slow(int on) { shake_slow = on; } /* (smooth motion's first-person view: the camera's offset and axes follow over about half a second, not a sixth) */

/* the frame the filter works in (rows: its three axes in the world): the car's turn about the up axis, so a corner is not a shake; or, for smooth motion's first-person view,
 * the car's body itself (its pitch and roll too), so the eye is held on the car and only slowly leaves it */
static float SF[3][3];
static void shake_to(const float in[3], float out[3]) {
  for (int k = 0; k < 3; ++k) out[k] = SF[k][0] * in[0] + SF[k][1] * in[1] + SF[k][2] * in[2];
}
static void shake_from(const float in[3], float out[3]) {
  for (int k = 0; k < 3; ++k) out[k] = SF[0][k] * in[0] + SF[1][k] * in[1] + SF[2][k] * in[2];
}

#define SHAKE_PASS 3.0f /* (units: about 40 cm) */
#define SHAKE_STOP 7.0f
static void shake_filter(car_state *c) {
  if (!shake_slow || M32(STATE) >= 4) { /* (only smooth motion's first-person lock filters the finished camera now: CAMERA SHAKE scales the arcade's shake itself, camera_call) */ /* (and no smoothing once the race is over, play states 4 and up: the finish's cameras are the arcade's own moves around the car, and a filter that follows it a fifth of a second late only makes it wobble; issue 41) */
    SK.on = 0;
    return;
  }
  float V[16];
  memcpy(V, c->cam_view, sizeof V);
  if (shake_slow) {
    const float *B = c->body;
    for (int k = 0; k < 3; ++k) SF[k][0] = B[4 * k], SF[k][1] = B[4 * k + 1], SF[k][2] = B[4 * k + 2];
  } else {
    const float sy = sinf(c->yaw), cy = cosf(c->yaw);
    const float F[3][3] = { { cy, 0.0f, -sy }, { 0.0f, 1.0f, 0.0f }, { sy, 0.0f, cy } };
    memcpy(SF, F, sizeof SF);
  }
  float cam[3] = { c->cam_pos[0] - c->pos[0], c->cam_pos[1] - c->pos[1], c->cam_pos[2] - c->pos[2] }, off[3], ax[3][3];
  shake_to(cam, off);
  for (int r = 0; r < 3; ++r) {
    const float w[3] = { V[r], V[4 + r], V[8 + r] };
    shake_to(w, ax[r]);
  }
  float d = 0, len = 1e-3f;
  for (int k = 0; k < 3; ++k) d += (off[k] - SK.off[k]) * (off[k] - SK.off[k]), len += SK.off[k] * SK.off[k];
  float fwd = ax[2][0] * SK.ax[2][0] + ax[2][1] * SK.ax[2][1] + ax[2][2] * SK.ax[2][2];
  (void)len;
  /* (a cut, a new view, the first frame: no smoothing across it. A cut is metres: the road's jolts move the roof view's eye a metre or more in a few steps, and a limit
   * relative to the offset (about 3 units) made the filter give up exactly there) */
  /* (and only a sample that stays that far is a cut: at 310 km/h the roof camera's samples jump 2 to 4 m fore and aft for a step or two on a steady road, which the black box
   * showed; each was taken for a cut and the eye went there, and then slid back for seconds. A few steps of far samples are left out, and the eye stays where it was.) */
  const int far = d > 40.0f * 40.0f || fwd < 0.95f;
  { /* test: MT3DX_SKLOG=1 logs the first-person lock's state every 6th step: where the arcade's camera is against the car (off), the lock's rest place, the roll of the view against the rest's */
    static int lg = -2, n;
    if (lg == -2) lg = getenv("MT3DX_SKLOG") != NULL;
    if (lg && shake_slow && ++n % 6 == 0) {
      float roll = ax[0][0] * SK.ax[0][0] + ax[0][1] * SK.ax[0][1] + ax[0][2] * SK.ax[0][2];
      fprintf(stderr, "sk: n %d on %d init_n %d wait %d far_n %d rej %d warm %d off %.1f %.1f %.1f rest %.1f %.1f %.1f d %.1f fwd %.4f rollcos %.4f state %d cd %.2f\n", n, SK.on, init_n, init_wait, far_n, slow_rej, slow_warm, (double)off[0], (double)off[1],
              (double)off[2], (double)SK.off[0], (double)SK.off[1], (double)SK.off[2], (double)d, (double)fwd, (double)roll, (int)M32(STATE), (double)c->race.countdown);
    }
  }
  if (shake_slow && init_n > 0 && SK.on && SK.view == P.view) {
    /* the rest place is the median of the first 12 samples after a cut, not the one sample the cut met (which can be one of the camera's outliers: the black box had a lane change at
     * 323 km/h swing the roof camera 4 to 6 m back for 0.4 s, and every rule that took such a swing for a cut left the eye there for seconds); the view follows the camera till then */
    /* (and the camera has to have stopped moving first: a cut to the first-person view after a rival's introduction, or at a restart, has the arcade's camera gliding from where it was
     * to its place over a second or more, and a rest place made of the first 12 steps of that glide held the view tilted and off the road for seconds, the 10-in-a-row's next rival
     * on the Thor. Samples that are still moving, in a restart's or an introduction's countdown, start the 12 over, 10 s at most (where the log showed the glide from the introduction last 5 s and the lock taken in its middle, 80 units behind the car): the view follows the camera
     * itself meanwhile, as the arcade has it.) */
    if (init_n >= 1 && init_wait < 600 && (c->race.countdown > 0.0f || M32(STATE) != 2)) { /* (a restart's or an introduction's glide takes 5 s or so and ends slowly: a tenth of a unit a step is still a move. In a race at speed the camera's own noise is as large as its moves, so a cut there takes its 12 samples as they come) */
      const float *po = init_off[init_n - 1], *pz = init_ax[init_n - 1][2], *px = init_ax[init_n - 1][0];
      float dd = 0;
      for (int k = 0; k < 3; ++k) dd += (off[k] - po[k]) * (off[k] - po[k]);
      const float fz = ax[2][0] * pz[0] + ax[2][1] * pz[1] + ax[2][2] * pz[2], fx = ax[0][0] * px[0] + ax[0][1] * px[1] + ax[0][2] * px[2]; /* (the view's direction and its roll) */
      if (dd > 0.01f || fz < 0.99998f || fx < 0.99998f) {
        ++init_wait;
        init_n = 1;
        memcpy(init_off[0], off, sizeof off), memcpy(init_ax[0], ax, sizeof ax);
        return;
      }
    }
    memcpy(init_off[init_n], off, sizeof off), memcpy(init_ax[init_n], ax, sizeof ax);
    if (++init_n >= 12) {
      float t[12];
      for (int k = 0; k < 3; ++k) {
        for (int i = 0; i < 12; ++i) t[i] = init_off[i][k];
        for (int i = 1; i < 12; ++i) for (int j = i; j > 0 && t[j] < t[j - 1]; --j) { float u = t[j]; t[j] = t[j - 1]; t[j - 1] = u; }
        SK.off[k] = 0.5f * (t[5] + t[6]);
        for (int q = 0; q < 3; ++q) {
          for (int i = 0; i < 12; ++i) t[i] = init_ax[i][q][k];
          for (int i = 1; i < 12; ++i) for (int j = i; j > 0 && t[j] < t[j - 1]; --j) { float u = t[j]; t[j] = t[j - 1]; t[j - 1] = u; }
          SK.ax[q][k] = 0.5f * (t[5] + t[6]);
        }
      }
      init_n = 0;
      slow_warm = 0;
      init_wait = 0;
    }
    return;
  }
  if (!SK.on || SK.view != P.view || (far && ++far_n > FAR_CUT)) {
    SK.on = 1, SK.view = P.view, slow_rej = slow_warm = far_n = 0;
    memcpy(SK.off, off, sizeof off), memcpy(SK.ax, ax, sizeof ax);
    if (shake_slow) {
      init_n = 1, init_wait = 0;
      memcpy(init_off[0], off, sizeof off), memcpy(init_ax[0], ax, sizeof ax);
    }
    return;
  }
  if (!far) far_n = 0;
  float a = shake_slow ? 0.02f : 0.1f; /* (a step is 1/60 s: 0.1 of the way is a time constant of about 0.16 s) */
  float s = shake_tenths / 10.0f;
  if (shake_slow) {
    /* smooth motion's first-person view keeps the arcade's shake, as the 60 Hz game has it, by the CAMERA SHAKE option: the camera's moves about the lock's rest place are let through (the bumps, the
     * engine's and the road's tremble), but not the swings of a few metres the roof camera makes now and then at speed (the black box: 2 to 6 m fore and aft for a step or a few), which
     * are let through less the further they are and not at all past a limit */
    const float dist = sqrtf(d);
    s *= dist < SHAKE_PASS ? 1.0f : dist > SHAKE_STOP ? 0.0f : (SHAKE_STOP - dist) / (SHAKE_STOP - SHAKE_PASS);
  }
  if (shake_slow) {
    /* smooth motion's first-person view: the eye is held on the car's body. The arcade's roof camera is not rigid on it: at the same places of a course (the spawn, a bend) it swings
     * 2 m or more forward and back of the eye's rest place, over a few steps, which a slow filter only spreads out. So the rest place is learned (slowly, from the samples that are near it)
     * and the samples far from it are left out; if they stay far (the view really moved) the rest place goes to them after two seconds. */
    if (d < 25.0f && fwd > 0.998f) {
      slow_rej = 0;
      /* (the rest place is learned in the first 1.5 s after a cut, then it hardly moves: the arcade's camera samples carry a metre or two of noise of their own at speed, and learning
       * from them at 2 % a step let a part of it through as a slight wobble that could be felt; 0.4 % follows the slow changes (speed, the body's pitch) and no more) */
      a = slow_warm < 90 ? 0.06f : 0.004f;
      ++slow_warm;
    } else {
      /* (a transient is left out, but the rest place does not wait and snap: the log's black box showed the roof camera sitting 0.6 to 0.7 m to one side of it for good, and the old
       * "stay far for two seconds, then go to the sample" made the view jump that far in one step, 5 times in a 100 s run. It slides towards the sample at 0.15 units a step (9 a second):
       * a swing of a few steps moves it a hair, a lasting move is followed in under a second) */
      a = 0.0f;
      ++slow_rej;
      if (!far && slow_rej > 30) { /* (a swing of a few tenths of a second is not followed at all) */
        const float dist = sqrtf(d), st = dist > 0.15f ? 0.15f / dist : 1.0f;
        for (int k = 0; k < 3; ++k) SK.off[k] += (off[k] - SK.off[k]) * st;
        for (int r = 0; r < 3; ++r)
          for (int k = 0; k < 3; ++k) SK.ax[r][k] += (ax[r][k] - SK.ax[r][k]) * 0.01f;
      }
    }
  }
  float o[3], x[3][3];
  for (int k = 0; k < 3; ++k) {
    SK.off[k] += (off[k] - SK.off[k]) * a;
    o[k] = SK.off[k] + (off[k] - SK.off[k]) * s;
    for (int r = 0; r < 3; ++r) SK.ax[r][k] += (ax[r][k] - SK.ax[r][k]) * a, x[r][k] = SK.ax[r][k] + (ax[r][k] - SK.ax[r][k]) * s;
  }
  /* an orthonormal frame again: the view direction (axis 2) kept, the others made square to it */
  float n2 = sqrtf(x[2][0] * x[2][0] + x[2][1] * x[2][1] + x[2][2] * x[2][2]);
  if (n2 < 1e-4f) return;
  for (int k = 0; k < 3; ++k) x[2][k] /= n2;
  float dp = x[0][0] * x[2][0] + x[0][1] * x[2][1] + x[0][2] * x[2][2];
  for (int k = 0; k < 3; ++k) x[0][k] -= dp * x[2][k];
  float n0 = sqrtf(x[0][0] * x[0][0] + x[0][1] * x[0][1] + x[0][2] * x[0][2]);
  if (n0 < 1e-4f) return;
  for (int k = 0; k < 3; ++k) x[0][k] /= n0;
  x[1][0] = x[2][1] * x[0][2] - x[2][2] * x[0][1];
  x[1][1] = x[2][2] * x[0][0] - x[2][0] * x[0][2];
  x[1][2] = x[2][0] * x[0][1] - x[2][1] * x[0][0];
  /* back to the world: the inverse turn */
  float p[3], R[3][3];
  shake_from(o, p);
  for (int r = 0; r < 3; ++r) shake_from(x[r], R[r]);
  for (int r = 0; r < 3; ++r) V[r] = R[r][0], V[4 + r] = R[r][1], V[8 + r] = R[r][2];
  for (int k = 0; k < 3; ++k) c->cam_pos[k] = c->pos[k] + p[k];
  for (int r = 0; r < 3; ++r) V[12 + r] = -(R[r][0] * c->cam_pos[0] + R[r][1] * c->cam_pos[1] + R[r][2] * c->cam_pos[2]);
  memcpy(c->cam_view, V, sizeof V);
}

/* CAMERA SHAKE at the source. CMachine::GetInfoCarCamera turns every view's camera by two small angles on top of its place: CCamSway's (the machine's +0xb7c: Drive
 * picks an amplitude from its table, +0xc/+0x10/+0x14 by the speed, and makes a pair of waves of the distance driven, +4 and +8) and CCamEff's (+0xb60: the kicks of
 * bumps, kerbs and hits, +0x14 and +0x18). The setting scales those for the camera's own call only, put back after it: the camera's moves and its following are the
 * arcade's as they are, only its shake is less. (It replaced a filter on the finished camera, which smoothed the camera's own swings and snapped across them.) */
static void camera_call(float s) {
  if (s >= 1.0f || M32(STATE) >= 4) { /* (the finish's cameras as the arcade has them; issue 41) */
    call(f_8982338, 1, P.cam);
    return;
  }
  const uint32_t eff = P.m + 0xb60u, tab = M32(P.m + 0xb7cu);
  const float e14 = MF(eff + 0x14u), e18 = MF(eff + 0x18u);
  float amp[3] = { 0, 0, 0 };
  WF(eff + 0x14u, e14 * s), WF(eff + 0x18u, e18 * s);
  if (tab)
    for (uint32_t i = 0; i < 3; ++i) amp[i] = MF(tab + 0xcu + 4u * i), WF(tab + 0xcu + 4u * i, amp[i] * s);
  call(f_8982338, 1, P.cam);
  WF(eff + 0x14u, e14), WF(eff + 0x18u, e18);
  if (tab)
    for (uint32_t i = 0; i < 3; ++i) WF(tab + 0xcu + 4u * i, amp[i]);
}

/* smooth motion's roof view: its camera without the shake, which is blended between two steps as the chase view's is, and the shake apart (cam_shake), put on
 * the blend at each frame as the newest step has it. The shake changes about every step, a buzz at 60 Hz that a blend between steps made a slow wobble (it is
 * why the roof view was drawn unblended); the camera's own path is smooth, and now it is drawn smooth. */
static int cam_split;
void car_cam_split(int on) { cam_split = on; }

/* An arcade view matrix made a true rotation about its true eye (out: the eye). The roof camera's axes are the arcade's cross products of two vectors, not
 * normalised, a few parts in 10000 off a rotation; the eye taken as -R^T t multiplies that by the camera's distance from the world's origin (up to 180000
 * units on the Wangan): it came out metres off the eye the arcade's matrix has, and jumped about with the car's heading. That was the roof camera's "swings
 * of 2 to 6 m" (the arcade's own eye is rigid on the car: CMachine::GetInfoCarCamera, its place plus the body's turn of (0, +0x64, 600)), unseen at 60 Hz,
 * where the matrix is drawn as it is, but the eye smooth motion blended. The eye is solved from the matrix (in double), the axes made orthonormal (the
 * forward one kept) and the translation made again from them. */
static void view_clean(float V[16], float eye[3]) {
  double A[3][3], t[3], e[3];
  for (int r = 0; r < 3; ++r) {
    for (int k = 0; k < 3; ++k) A[r][k] = V[4 * k + r];
    t[r] = V[12 + r];
  }
  /* A e = -t, by Cramer's rule */
  double det = A[0][0] * (A[1][1] * A[2][2] - A[1][2] * A[2][1]) - A[0][1] * (A[1][0] * A[2][2] - A[1][2] * A[2][0]) + A[0][2] * (A[1][0] * A[2][1] - A[1][1] * A[2][0]);
  if (fabs(det) < 1e-6) {
    for (int j = 0; j < 3; ++j) eye[j] = -(V[12] * V[4 * j] + V[13] * V[4 * j + 1] + V[14] * V[4 * j + 2]);
    return;
  }
  for (int j = 0; j < 3; ++j) {
    double B[3][3];
    memcpy(B, A, sizeof B);
    for (int r = 0; r < 3; ++r) B[r][j] = -t[r];
    e[j] = (B[0][0] * (B[1][1] * B[2][2] - B[1][2] * B[2][1]) - B[0][1] * (B[1][0] * B[2][2] - B[1][2] * B[2][0]) + B[0][2] * (B[1][0] * B[2][1] - B[1][1] * B[2][0])) / det;
  }
  /* the rows: forward (2) normalised, right (0) = up x forward, up (1) = forward x right, each keeping the side the arcade's had */
  double *f = A[2], n = sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
  for (int k = 0; k < 3; ++k) f[k] /= n;
  double x[3] = { A[1][1] * f[2] - A[1][2] * f[1], A[1][2] * f[0] - A[1][0] * f[2], A[1][0] * f[1] - A[1][1] * f[0] };
  n = sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
  if (x[0] * A[0][0] + x[1] * A[0][1] + x[2] * A[0][2] < 0) n = -n;
  for (int k = 0; k < 3; ++k) A[0][k] = x[k] / n;
  double y[3] = { f[1] * A[0][2] - f[2] * A[0][1], f[2] * A[0][0] - f[0] * A[0][2], f[0] * A[0][1] - f[1] * A[0][0] };
  double sy = y[0] * A[1][0] + y[1] * A[1][1] + y[2] * A[1][2] < 0 ? -1.0 : 1.0;
  for (int k = 0; k < 3; ++k) A[1][k] = sy * y[k];
  for (int r = 0; r < 3; ++r) {
    for (int k = 0; k < 3; ++k) V[4 * k + r] = (float)A[r][k];
    V[12 + r] = (float)-(A[r][0] * e[0] + A[r][1] * e[1] + A[r][2] * e[2]);
    eye[r] = (float)e[r];
  }
}

static float cam_wrap_pi(float a) {
  while (a > 3.14159265f) a -= 6.28318530f;
  while (a < -3.14159265f) a += 6.28318530f;
  return a;
}

static void cam_build_lookat(float V[16], float eye_out[3], const float eye[3], const float at[3], const float up[3]) {
  float f[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] };
  float fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
  if (fl < 1e-5f) { f[0] = 0; f[1] = 0; f[2] = 1; fl = 1; }
  f[0] /= fl; f[1] /= fl; f[2] /= fl;
  /* GL camera: +Z points backward (-f), +X = f x up, +Y = s x f */
  float s[3] = { f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0] };
  float sl = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
  if (sl < 1e-5f) { s[0] = 1; s[1] = 0; s[2] = 0; sl = 1; }
  s[0] /= sl; s[1] /= sl; s[2] /= sl;
  float u[3] = { s[1] * f[2] - s[2] * f[1], s[2] * f[0] - s[0] * f[2], s[0] * f[1] - s[1] * f[0] };
  memset(V, 0, 16 * sizeof(float));
  V[0] = s[0];  V[4] = s[1];  V[8]  = s[2];
  V[1] = u[0];  V[5] = u[1];  V[9]  = u[2];
  V[2] = -f[0]; V[6] = -f[1]; V[10] = -f[2];
  V[12] = -(s[0] * eye[0] + s[1] * eye[1] + s[2] * eye[2]);
  V[13] = -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]);
  V[14] =  (f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2]);
  V[15] = 1.0f;
  eye_out[0] = eye[0]; eye_out[1] = eye[1]; eye_out[2] = eye[2];
}

#ifndef FURA_LITE
static sc_car showcase_car(const car_state *c) {
  const float w = fabsf(c->tyre[CAR_FL][12]), zf = c->tyre[CAR_FL][14], zr = c->tyre[CAR_RL][14];
  return (sc_car){ w > 2.0f ? w : 7.5f, zf > 4.0f ? zf : 13.0f, zr < -4.0f ? zr : -13.0f, car_body_top() };
}
float car_body_top(void) { return P.hood_max_y > 8.0f ? P.hood_max_y : 13.0f; }
void car_cam_lookat(float V[16], float eye_out[3], const float eye[3], const float at[3], const float up[3]) { cam_build_lookat(V, eye_out, eye, at, up); }
#endif

static void lab_scale_cam(car_state *c) {
  /* Experimental Lab: scale camera eye around the car's ground origin by LAB.car_scale
   * so the player's car stays the EXACT same size on screen while the surrounding
   * highway, signs, and normal-sized traffic feel giant (Micro RC) or tiny (Giant Car). */
  if (!LAB.active || LAB.cam_fixed || LAB.car_scale == 1.0f || M32(STATE) >= 4) return;
  float cs = LAB.car_scale;
  const float *B = c->body;
  float px = B[12], py = B[13], pz = B[14];
  float ex = px + (c->cam_pos[0] - px) * cs;
  float ey = py + (c->cam_pos[1] - py) * cs;
  float ez = pz + (c->cam_pos[2] - pz) * cs;
  c->cam_pos[0] = ex;
  c->cam_pos[1] = ey;
  c->cam_pos[2] = ez;
  float *V = c->cam_view;
  V[12] = -(V[0] * ex + V[4] * ey + V[8]  * ez);
  V[13] = -(V[1] * ex + V[5] * ey + V[9]  * ez);
  V[14] = -(V[2] * ex + V[6] * ey + V[10] * ez);
  float nc = c->cam_near * cs;
  if (nc < 0.35f) nc = 0.35f;
  if (nc > 5.0f)  nc = 5.0f;
  c->cam_near = nc;
}

static void apply_custom_cameras(car_state *c, int from_arcade);

static void read_camera(car_state *c) {
  /* Hood uses CAR_VIEW_ROOF for arcade physics so GetInfoCarMirror computes the clean roof rearview mirror */
  int phys_view = (P.view == CAR_VIEW_ROOF || P.view == CAR_VIEW_HOOD) ? CAR_VIEW_ROOF : CAR_VIEW_BEHIND;
  W32(PLAY_VIEW, (uint32_t)phys_view);
  const float s = shake_tenths >= 10 ? 1.0f : shake_tenths / 10.0f;
  for (int i = 0; i < 9; ++i) c->cam_shake[i] = i % 4 == 0 ? 1.0f : 0.0f;
  if (cam_split && P.view == CAR_VIEW_ROOF && M32(STATE) < 4) {
    float sv[16];
    camera_call(s), memcpy(sv, VA(P.cam), sizeof sv);
    camera_call(0.0f);
    const float *b = (const float *)VA(P.cam); /* (GetInfoCarCamera changes nothing: two calls in a step give the same camera, and the shake only turns it about the eye, logged) */
    /* the shake as a turn of the camera's own frame: D = Rs Rb^T (R[r][k] = view[4k + r]) */
    for (int r = 0; r < 3; ++r)
      for (int k = 0; k < 3; ++k) c->cam_shake[3 * r + k] = sv[r] * b[k] + sv[4 + r] * b[4 + k] + sv[8 + r] * b[8 + k];
  } else
    camera_call(s);
  memcpy(c->cam_view, VA(P.cam), sizeof c->cam_view);
  view_clean(c->cam_view, c->cam_pos);
  shake_filter(c);
  c->cam_fov = MF(P.cam + 0x40);
  c->cam_near = MF(P.cam + 0x44);
  c->cam_blur = fminf(1.0f, fmaxf(0.0f, MF(P.cam + 0x48)));
  apply_custom_cameras(c, 1);
}

static void apply_custom_cameras(car_state *c, int from_arcade) {
  /* SHOWCASE (src/showcase.h), the idle camera: starts after 6s idle (kmh < 2.5) or manually via B / SELECT when stationary */
  float abs_kmh = fabsf(car_kmh(c));
  float gas_in = (from_arcade && P.m) ? MF(P.m + 0xb04u + 4) : c->phys.in_gas;
  P.last_kmh = abs_kmh;
#ifndef FURA_LITE
  if ((!from_arcade || M32(STATE) < 4) && c->race.state == CAR_RACE_RUN) {
    if (abs_kmh < 2.5f && gas_in < 0.05f) {
      if (!P.cine_on && ++P.idle_frames >= 360) {
        cine_start();
      }
    } else if (abs_kmh >= 4.0f || gas_in > 0.12f) {
      P.cine_on = 0;
      P.idle_frames = 0;
    }
  } else {
    P.cine_on = 0;
    P.idle_frames = 0;
  }
#else
  P.cine_on = 0;
  P.idle_frames = 0;
#endif
  c->cinematic = P.cine_on && P.cine_t >= 0.0f;

#ifndef FURA_LITE
  P.cine_bar = fmaxf(0.0f, fminf(1.0f, P.cine_bar + (P.cine_on ? 1.0f / 50.0f : -1.0f / 20.0f)));
  c->cine_t = P.cine_t, c->cine_bar = sc_smooth(P.cine_bar);
  c->cine_soon = P.cine_on || P.idle_frames > 200;
  if (P.cine_on && !(P.cine_t < 0.0f && P.cine_t + 1.0f / 60.0f >= 0.0f && cine_ready && !cine_ready(c->body + 12, 150.0f) && ++P.cine_wait < 120)) P.cine_t += 1.0f / 60.0f;
  if (c->cinematic) {
    const float *B = c->body, wup[3] = { 0.0f, 1.0f, 0.0f };
    const sc_frame at_car = { { B[12], B[13], B[14] }, atan2f(B[8], B[10]), B[1], B[9] };
    const sc_car car = showcase_car(c);
    sc_when s = sc_at_time(P.cine_t);
    sc_shot o;
    float eye[3], at[3];
    if (P.cine_k != s.k) { /* (a shot with a wall in its way is another one, for all of it) */
      P.cine_k = s.k;
      sc_pick(&s, &at_car, &car, cine_way);
      P.cine_shot = s.shot, P.cine_flip = s.flip;
    }
    sc_place(P.cine_shot, P.cine_flip, s.t / s.len, &car, &o);
    sc_world(&at_car, o.eye, eye), sc_world(&at_car, o.at, at);
    cam_build_lookat(c->cam_view, c->cam_pos, eye, at, wup);
    c->cam_fov = sc_lens(&o, eye, at);
    c->cam_near = 1.5f;
    lab_scale_cam(c);
    c->view = P.view;
    c->mirror = 0;
    return;
  }
#endif

  /* Custom camera overrides (Hood, Dynamic Chase, Action, No Hesi 360, Drift & FPV Drone) during active driving */
  if ((P.view == CAR_VIEW_HOOD || P.view == CAR_VIEW_CHASE || P.view == CAR_VIEW_ACTION ||
       P.view == CAR_VIEW_NOHESI || P.view == CAR_VIEW_DRIFT || P.view == CAR_VIEW_DRONE) && (!from_arcade || M32(STATE) < 4)) {
    const float *B = c->body;
    const float pos[3] = { B[12], B[13], B[14] };
    const float rgt[3] = { B[0], B[1], B[2] };
    const float upv[3] = { B[4], B[5], B[6] };
    const float fwd[3] = { B[8], B[9], B[10] };
    float kmh = car_kmh(c);
    float sfrac = kmh / 300.0f;
    if (sfrac < 0.0f) sfrac = 0.0f;
    if (sfrac > 1.15f) sfrac = 1.15f;
    int dm = chase_dist_mode < 0 ? 0 : chase_dist_mode > 3 ? 3 : chase_dist_mode;

    if (P.view == CAR_VIEW_HOOD) {
      /* Adapt hood camera height/forward offset to the car model's actual bounding box
       * (prevents clipping inside tall vans like HIACE while keeping sports cars right on the hood). */
      float my = P.hood_max_y > 8.0f ? P.hood_max_y : 13.0f;
      float mz = P.hood_max_z > 10.0f ? P.hood_max_z : 22.0f;
      float h_up, h_fwd, h_drop;
      if (my > 15.0f) {
        /* Tall cab-over van / kei (e.g. HIACE): mount cleanly above the front roof brow */
        h_up = my + 1.4f;
        h_fwd = mz * 0.45f;
        h_drop = 6.8f;
      } else {
        /* Sports car / coupe / sedan: mount at windshield base looking out over the hood */
        h_up = my - 1.5f;
        if (h_up < 10.8f) h_up = 10.8f;
        h_fwd = 4.2f;
        h_drop = 4.8f;
      }
      float eye[3] = {
        pos[0] + upv[0] * h_up + fwd[0] * h_fwd,
        pos[1] + upv[1] * h_up + fwd[1] * h_fwd,
        pos[2] + upv[2] * h_up + fwd[2] * h_fwd
      };
      float at[3] = {
        eye[0] + fwd[0] * 140.0f - upv[0] * h_drop,
        eye[1] + fwd[1] * 140.0f - upv[1] * h_drop,
        eye[2] + fwd[2] * 140.0f - upv[2] * h_drop
      };
      cam_build_lookat(c->cam_view, c->cam_pos, eye, at, upv);
      c->cam_fov = 1.16f + 0.11f * sfrac;
      c->cam_near = 1.5f;
    } else if (P.view == CAR_VIEW_NOHESI) {
      /* Experimental No Hesi 360/GoPro Rear-Boom Cam: rigidly bolted behind the trunk with ultra-wide 360 FOV */
      static const float NH_BACK[4] = { 25.5f, 32.0f, 39.5f, 36.0f };
      static const float NH_UP[4]   = { 12.0f, 13.8f, 15.8f, 20.5f };
      float my = P.hood_max_y > 8.0f ? P.hood_max_y : 13.0f;
      float tall_add = my > 15.0f ? (my - 13.0f) * 0.65f : 0.0f;
      P.action_phase += (1.0f / 60.0f) * (28.0f + 32.0f * sfrac);
      float vib = kmh > 170.0f ? ((kmh - 170.0f) / 160.0f) : 0.0f;
      if (vib > 1.0f) vib = 1.0f;
      float vx = sinf(P.action_phase * 2.1f) * 0.14f * vib;
      float vy = cosf(P.action_phase * 2.9f) * 0.16f * vib;
      float back = NH_BACK[dm] + 2.5f * sfrac;
      float h_up = NH_UP[dm] + tall_add;
      float eye[3] = {
        pos[0] - fwd[0] * back + upv[0] * (h_up + vy) + rgt[0] * vx,
        pos[1] - fwd[1] * back + upv[1] * (h_up + vy) + rgt[1] * vx,
        pos[2] - fwd[2] * back + upv[2] * (h_up + vy) + rgt[2] * vx
      };
      float at[3] = {
        pos[0] + fwd[0] * 75.0f + upv[0] * (7.2f + tall_add * 0.5f),
        pos[1] + fwd[1] * 75.0f + upv[1] * (7.2f + tall_add * 0.5f),
        pos[2] + fwd[2] * 75.0f + upv[2] * (7.2f + tall_add * 0.5f)
      };
      /* Use car's own upv so the GoPro boom tilts/rolls rigidly with the chassis */
      cam_build_lookat(c->cam_view, c->cam_pos, eye, at, upv);
      c->cam_fov = 1.62f + 0.20f * sfrac; /* ultra-wide 360-cam / GoPro SuperView feel */
      c->cam_near = 1.2f;
    } else if (P.view == CAR_VIEW_DRONE) {
      /* Experimental FPV Chase Drone Cam: true 3D world-space spring flight with banking roll & cornering swoop */
      static const float DR_BACK[4] = { 46.0f, 56.0f, 68.0f, 64.0f };
      static const float DR_UP[4]   = { 17.5f, 20.5f, 23.5f, 30.0f };
      const float dt = 1.0f / 60.0f;
      float car_yaw = atan2f(fwd[0], fwd[2]);
      float track_yaw = car_yaw;
      float slip = 0.0f;
      if (c->vel_ok && kmh > 25.0f) {
        float vh = sqrtf(c->vel[0] * c->vel[0] + c->vel[2] * c->vel[2]);
        if (vh > 0.5f) {
          float vyaw = atan2f(c->vel[0], c->vel[2]);
          float diff = cam_wrap_pi(vyaw - car_yaw);
          if (fabsf(diff) < 1.3f) {
            float blend = (kmh - 25.0f) / 55.0f;
            if (blend > 1.0f) blend = 1.0f;
            track_yaw = cam_wrap_pi(car_yaw + diff * blend * 0.75f);
            slip = diff * blend;
          }
        }
      }
      P.drone_phase += dt * (0.55f + 0.45f * sfrac);
      float tfwd[3] = { sinf(track_yaw), fwd[1] * 0.4f, cosf(track_yaw) };
      float tl = sqrtf(tfwd[0] * tfwd[0] + tfwd[1] * tfwd[1] + tfwd[2] * tfwd[2]);
      if (tl > 1e-5f) { tfwd[0] /= tl; tfwd[1] /= tl; tfwd[2] /= tl; }
      float trgt[3] = { tfwd[2], 0.0f, -tfwd[0] };

      /* Gentle FPV weave + corner outside-swing */
      float weave = sinf(P.drone_phase) * (4.5f + 3.0f * sfrac) + slip * 26.0f;
      if (weave > 18.0f) weave = 18.0f;
      if (weave < -18.0f) weave = -18.0f;
      float bob = sinf(P.drone_phase * 1.6f) * 1.4f;
      float tdist = DR_BACK[dm] + 12.0f * sfrac;
      float thgt  = DR_UP[dm] + bob - 2.0f * sfrac;
      float goal[3] = {
        pos[0] - tfwd[0] * tdist + trgt[0] * weave,
        pos[1] - tfwd[1] * tdist + thgt,
        pos[2] - tfwd[2] * tdist + trgt[2] * weave
      };

      float dx0 = goal[0] - P.drone_pos[0], dy0 = goal[1] - P.drone_pos[1], dz0 = goal[2] - P.drone_pos[2];
      float d2 = dx0 * dx0 + dy0 * dy0 + dz0 * dz0;
      if (!P.drone_init || d2 > 220.0f * 220.0f) {
        P.drone_pos[0] = goal[0]; P.drone_pos[1] = goal[1]; P.drone_pos[2] = goal[2];
        P.drone_vel[0] = P.drone_vel[1] = P.drone_vel[2] = 0.0f;
        P.drone_roll = 0.0f;
        P.drone_init = 1;
      } else {
        /* Responsive 3D critically-damped flight spring so drone swoops smoothly without losing the car at 320 km/h */
        const float k_pos = (chase_feel_mode == 0) ? 14.0f : (chase_feel_mode == 2) ? 7.5f : 10.5f;
        const float damp  = 2.0f * 0.85f * k_pos;
        float car_v[3] = { c->vel_ok ? c->vel[0] : 0.0f, c->vel_ok ? c->vel[1] : 0.0f, c->vel_ok ? c->vel[2] : 0.0f };
        for (int a = 0; a < 3; ++a) {
          float err = goal[a] - P.drone_pos[a];
          float verr = car_v[a] - P.drone_vel[a];
          P.drone_vel[a] += (k_pos * k_pos * err + damp * verr) * dt;
          P.drone_pos[a] += P.drone_vel[a] * dt;
        }
        /* Clamp vertical range so drone never clips below road or too high into tunnel ceiling */
        if (P.drone_pos[1] < pos[1] + 8.5f) P.drone_pos[1] = pos[1] + 8.5f;
        if (P.drone_pos[1] > pos[1] + 36.0f) P.drone_pos[1] = pos[1] + 36.0f;
      }

      /* Bank the FPV horizon into lateral flight motion + drift angle */
      float lat_err = (goal[0] - P.drone_pos[0]) * trgt[0] + (goal[2] - P.drone_pos[2]) * trgt[2];
      float troll = (-lat_err * 0.012f) - (slip * 0.25f) - (weave * 0.004f);
      if (troll > 0.14f) troll = 0.14f;
      if (troll < -0.14f) troll = -0.14f;
      P.drone_roll += (troll - P.drone_roll) * 0.08f;

      float at[3] = {
        pos[0] + fwd[0] * 14.0f,
        pos[1] + fwd[1] * 14.0f + 7.8f,
        pos[2] + fwd[2] * 14.0f
      };
      float sr = sinf(P.drone_roll), cr = cosf(P.drone_roll);
      float dup[3] = { trgt[0] * sr, cr, trgt[2] * sr };
      cam_build_lookat(c->cam_view, c->cam_pos, P.drone_pos, at, dup);
      c->cam_fov = 1.24f + 0.18f * sfrac;
    } else {
      /* Distance presets: 0 NEAR (ARCADE), 1 MEDIUM, 2 FAR, 3 HIGH */
      static const float DIST_BASE[4] = { 43.5f, 52.0f, 61.5f, 59.0f };
      static const float DIST_HGT[4]  = { 14.8f, 16.8f, 19.0f, 25.5f };
      static const float DIST_AT_Y[4] = {  8.6f,  9.4f, 10.2f,  9.0f };
      int is_action = (P.view == CAR_VIEW_ACTION);
      int is_drift  = (P.view == CAR_VIEW_DRIFT);

      float car_yaw = atan2f(fwd[0], fwd[2]);
      float target_yaw = car_yaw;
      float slip_diff = 0.0f;
      if (c->vel_ok && kmh > 20.0f) {
        float vh = sqrtf(c->vel[0] * c->vel[0] + c->vel[2] * c->vel[2]);
        if (vh > 0.5f) {
          float vyaw = atan2f(c->vel[0], c->vel[2]);
          float diff = cam_wrap_pi(vyaw - car_yaw);
          if (fabsf(diff) < 1.35f) { /* ignore reverse */
            float blend = (kmh - 20.0f) / 45.0f;
            if (blend > 1.0f) blend = 1.0f;
            /* Drift Cam locks strongly (92%) to travel velocity so the car swings wide across frame */
            float w = is_drift ? 0.92f : is_action ? 0.82f : ((chase_feel_mode == 0) ? 0.45f : (chase_feel_mode == 2) ? 0.80f : 0.65f);
            target_yaw = cam_wrap_pi(car_yaw + diff * blend * w);
            slip_diff = diff * blend;
          }
        }
      }
      const float dt = 1.0f / 60.0f;
      if (!P.chase_init) {
        P.chase_yaw = car_yaw;
        P.chase_yaw_v = 0.0f;
        P.chase_dist = DIST_BASE[dm];
        P.chase_fov = is_action ? 1.18f : is_drift ? 1.20f : 1.14f;
        P.action_roll = 0.0f;
        P.action_lat = 0.0f;
        P.action_prev_kmh = kmh;
        P.action_phase = 0.0f;
        P.chase_init = 1;
      } else {
        float omega = (chase_feel_mode == 0) ? 10.5f : (chase_feel_mode == 2) ? 4.8f : 7.2f;
        if (is_action) omega *= 0.72f;
        else if (is_drift) omega *= 0.85f;
        const float zeta = is_action ? 0.86f : 0.92f;
        float err = cam_wrap_pi(target_yaw - P.chase_yaw);
        P.chase_yaw_v += (omega * omega * err - 2.0f * zeta * omega * P.chase_yaw_v) * dt;
        P.chase_yaw = cam_wrap_pi(P.chase_yaw + P.chase_yaw_v * dt);
      }

      if (is_action) {
        /* Experimental Need for Speed Action Cam: low aggressive stance, accel pullback, cornering swing & Dutch roll */
        float accel = kmh - P.action_prev_kmh;
        P.action_prev_kmh = kmh;
        if (accel < -2.0f) accel = -2.0f;
        if (accel > 4.0f) accel = 4.0f;
        float yaw_lag = cam_wrap_pi(car_yaw - P.chase_yaw);
        float turn_sig = yaw_lag * 1.4f - slip_diff * 0.7f;
        if (turn_sig > 0.35f) turn_sig = 0.35f;
        if (turn_sig < -0.35f) turn_sig = -0.35f;

        float tdist = (DIST_BASE[dm] - 3.0f) + 13.5f * sfrac + accel * 2.2f;
        P.chase_dist += (tdist - P.chase_dist) * 0.07f;
        float tfov = 1.18f + 0.24f * sfrac + (accel > 0.0f ? accel * 0.018f : 0.0f);
        P.chase_fov += (tfov - P.chase_fov) * 0.08f;

        float tlat = -turn_sig * 22.0f; /* swing camera outside the corner to reveal side profile */
        P.action_lat += (tlat - P.action_lat) * 0.08f;
        float troll = turn_sig * 0.22f; /* subtle +/-4.4 deg Dutch-angle banking into turn */
        P.action_roll += (troll - P.action_roll) * 0.08f;

        P.action_phase += dt * (22.0f + 26.0f * sfrac);
        float rumble = (kmh > 200.0f) ? ((kmh - 200.0f) / 140.0f) : 0.0f;
        if (rumble > 1.0f) rumble = 1.0f;
        float sh_y = sinf(P.action_phase * 1.7f) * 0.14f * rumble;
        float sh_x = cosf(P.action_phase * 2.3f) * 0.10f * rumble;

        float cfwd[3] = { sinf(P.chase_yaw), fwd[1] * 0.50f, cosf(P.chase_yaw) };
        float cl = sqrtf(cfwd[0] * cfwd[0] + cfwd[1] * cfwd[1] + cfwd[2] * cfwd[2]);
        if (cl > 1e-5f) { cfwd[0] /= cl; cfwd[1] /= cl; cfwd[2] /= cl; }
        /* Right vector perpendicular to cfwd on XZ plane */
        float crgt[3] = { cfwd[2], 0.0f, -cfwd[0] };
        float rl = sqrtf(crgt[0] * crgt[0] + crgt[2] * crgt[2]);
        if (rl > 1e-5f) { crgt[0] /= rl; crgt[2] /= rl; }

        float h_eye = (DIST_HGT[dm] - 2.4f) - 1.2f * sfrac; /* drops lower at high speed */
        float eye[3] = {
          pos[0] - cfwd[0] * P.chase_dist + crgt[0] * (P.action_lat + sh_x),
          pos[1] - cfwd[1] * P.chase_dist + h_eye + sh_y,
          pos[2] - cfwd[2] * P.chase_dist + crgt[2] * (P.action_lat + sh_x)
        };
        float at[3] = {
          pos[0] + fwd[0] * 22.0f + crgt[0] * (P.action_lat * 0.25f),
          pos[1] + fwd[1] * 22.0f + (DIST_AT_Y[dm] - 0.8f),
          pos[2] + fwd[2] * 22.0f + crgt[2] * (P.action_lat * 0.25f)
        };
        float sr = sinf(P.action_roll), cr = cosf(P.action_roll);
        float rup[3] = { crgt[0] * sr, cr, crgt[2] * sr };
        cam_build_lookat(c->cam_view, c->cam_pos, eye, at, rup);
        c->cam_fov = P.chase_fov;
      } else if (is_drift) {
        /* Experimental Drift Cam: trails velocity heading, looks ahead toward corner exit so slide angle stands out */
        float slip_mag = fabsf(slip_diff);
        float tdist = (DIST_BASE[dm] + 3.0f) + 6.5f * sfrac + slip_mag * 12.0f;
        P.chase_dist += (tdist - P.chase_dist) * 0.08f;
        float tfov = 1.20f + 0.14f * sfrac + slip_mag * 0.10f;
        P.chase_fov += (tfov - P.chase_fov) * 0.08f;

        float cfwd[3] = { sinf(P.chase_yaw), fwd[1] * 0.50f, cosf(P.chase_yaw) };
        float cl = sqrtf(cfwd[0] * cfwd[0] + cfwd[1] * cfwd[1] + cfwd[2] * cfwd[2]);
        if (cl > 1e-5f) { cfwd[0] /= cl; cfwd[1] /= cl; cfwd[2] /= cl; }
        float eye[3] = {
          pos[0] - cfwd[0] * P.chase_dist,
          pos[1] - cfwd[1] * P.chase_dist + (DIST_HGT[dm] + 1.4f),
          pos[2] - cfwd[2] * P.chase_dist
        };
        /* Look toward travel direction (corner exit) rather than car's nose */
        float at[3] = {
          pos[0] + cfwd[0] * 28.0f,
          pos[1] + cfwd[1] * 28.0f + DIST_AT_Y[dm],
          pos[2] + cfwd[2] * 28.0f
        };
        const float wup[3] = { 0.0f, 1.0f, 0.0f };
        cam_build_lookat(c->cam_view, c->cam_pos, eye, at, wup);
        c->cam_fov = P.chase_fov;
      } else {
        /* Dynamic / Traditional Racing Chase Cam */
        float tdist = DIST_BASE[dm] + 7.5f * sfrac;
        P.chase_dist += (tdist - P.chase_dist) * 0.08f;
        float tfov = 1.14f + 0.16f * sfrac;
        P.chase_fov += (tfov - P.chase_fov) * 0.08f;

        float cfwd[3] = { sinf(P.chase_yaw), fwd[1] * 0.55f, cosf(P.chase_yaw) };
        float cl = sqrtf(cfwd[0] * cfwd[0] + cfwd[1] * cfwd[1] + cfwd[2] * cfwd[2]);
        if (cl > 1e-5f) { cfwd[0] /= cl; cfwd[1] /= cl; cfwd[2] /= cl; }
        float eye[3] = {
          pos[0] - cfwd[0] * P.chase_dist,
          pos[1] - cfwd[1] * P.chase_dist + DIST_HGT[dm],
          pos[2] - cfwd[2] * P.chase_dist
        };
        float at[3] = {
          pos[0] + fwd[0] * 16.0f,
          pos[1] + fwd[1] * 16.0f + DIST_AT_Y[dm],
          pos[2] + fwd[2] * 16.0f
        };
        const float wup[3] = { 0.0f, 1.0f, 0.0f };
        cam_build_lookat(c->cam_view, c->cam_pos, eye, at, wup);
        c->cam_fov = P.chase_fov;
      }
    }
  } else if (P.view == CAR_VIEW_BEHIND && (!from_arcade || M32(STATE) < 4)) {
    /* Global Camera Distance also applies to Original Arcade Chase (0 = NEAR (ARCADE) untouched) */
    int dm = chase_dist_mode < 0 ? 0 : chase_dist_mode > 3 ? 3 : chase_dist_mode;
    if (dm > 0) {
      static const float ARC_BACK[4] = { 0.0f, 8.5f, 18.0f, 15.5f };
      static const float ARC_UP[4]   = { 0.0f, 2.0f,  4.2f, 10.5f };
      float db = ARC_BACK[dm], du = ARC_UP[dm];
      c->cam_view[13] -= du;
      c->cam_view[14] -= db;
      c->cam_pos[0] += c->cam_view[2] * db + c->cam_view[1] * du;
      c->cam_pos[1] += c->cam_view[6] * db + c->cam_view[5] * du;
      c->cam_pos[2] += c->cam_view[10] * db + c->cam_view[9] * du;
    }
    P.chase_init = 0;
    P.drone_init = 0;
  } else {
    P.chase_init = 0;
    P.drone_init = 0;
  }

  /* Scale camera offset around car when Experimental Lab car scaling is active */
  lab_scale_cam(c);

  /* the back mirror's (clRaceThread::yield: CSeq::GetInfoMirrorCamera, CMachine's
   * GetInfoCarMirror: no sway), shown in Bumper/Roof cam and Hood cam */
  c->view = P.view;
  if (from_arcade) {
    c->mirror = (P.view == CAR_VIEW_ROOF || P.view == CAR_VIEW_HOOD) && P.mirror && (call(f_8982580, 1, P.mirror) & 0xff);
    if (c->mirror) {
      memcpy(c->mirror_view, VA(P.mirror), sizeof c->mirror_view);
      float me[3];
      view_clean(c->mirror_view, me);
      c->mirror_fov = MF(P.mirror + 0x40);
      c->mirror_near = MF(P.mirror + 0x44);
    }
  } else {
    if (P.view == CAR_VIEW_ROOF) {
      /* Bumper/Roof view in open-world Free Roam */
      const float *B = c->body;
      float eye[3] = { B[12] + B[8] * 14.0f + B[4] * 9.5f, B[13] + B[9] * 14.0f + B[5] * 9.5f, B[14] + B[10] * 14.0f + B[6] * 9.5f };
      float at[3]  = { eye[0] + B[8] * 60.0f, eye[1] + B[9] * 60.0f, eye[2] + B[10] * 60.0f };
      const float wup[3] = { 0.0f, 1.0f, 0.0f };
      cam_build_lookat(c->cam_view, c->cam_pos, eye, at, wup);
      c->cam_fov = 1.15f;
    }
    c->mirror = (P.view == CAR_VIEW_ROOF || P.view == CAR_VIEW_HOOD);
    if (c->mirror) {
      const float *B = c->body;
      float eye[3] = { B[12] - B[8] * 12.0f + B[4] * 12.0f, B[13] - B[9] * 12.0f + B[5] * 12.0f, B[14] - B[10] * 12.0f + B[6] * 12.0f };
      float at[3]  = { eye[0] - B[8] * 80.0f, eye[1] - B[9] * 80.0f, eye[2] - B[10] * 80.0f };
      const float wup[3] = { 0.0f, 1.0f, 0.0f };
      float me[3];
      cam_build_lookat(c->mirror_view, me, eye, at, wup);
      c->mirror_fov = 1.05f;
      c->mirror_near = 1.5f;
    }
  }
}

void car_apply_freeroam_camera(car_state *c) {
  if (!c) return;
  for (int i = 0; i < 9; ++i) c->cam_shake[i] = i % 4 == 0 ? 1.0f : 0.0f;
  apply_custom_cameras(c, 0);
}

void car_view(int view) {
  if (view < 0 || view >= CAR_VIEW_COUNT) view = CAR_VIEW_BEHIND;
  if (P.view != view) { P.chase_init = 0; P.drone_init = 0; }
  P.view = view;
}

/* SInfoJctBlockDisp, as CSeq::GetInfoJctBlockDisp gets it for clCourseArrow: the two
 * junction blocks (arrow boards closing the branches off the course) to show now. */
static void read_jct_blocks(car_state *c) {
  if (P.freeroam_unchained) {
    c->jct_block[0] = c->jct_block[1] = 0;
    return;
  }
  call(f_89c4000, 3, P.jct, M32(P.m + M_AREA_PROC), P.m + M_AREA_PROC + 4);
  for (int i = 0; i < 2; i++) c->jct_block[i] = (int)M32(P.jct + 4 * i);
}

/* The time attack's consoles: S2DInfoRace (+4 time left, +8 time since the start, +0xc mm
 * to the goal) and S2DInfoMap (+0 area, +4 the next, +8 z, +0xc x in display units, +0x10
 * heading), as CSeq hands them to clStandardConsole and clMiniMap; the sections from the
 * CTimeKeeper the way clWorkSpace gets them for the section times. */
static void read_race(car_race *r) {
  call(f_8983950, 1, P.info_race);
  call(f_8983874, 1, P.info_map);
  call(f_898380c, 1, P.info_sign);
  memset(VA(P.info_jct), 0, 0x20);
  call(f_8982f4c, 1, P.info_jct);
  r->jct_state = (int)M32(P.info_jct), r->jct_area[0] = (int)M32(P.info_jct + 4), r->jct_area[1] = (int)M32(P.info_jct + 8);
  /* the wall is read as it goes to deciding (clCourseJunctionManager::update sets its two boards up then) */
  if (r->jct_state == 1 && P.jct_prev != 1) {
    call(f_8983cd8, 3, P.jct_line, P.jct_line + 12, P.jct_line + 24);
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) P.jct_saved[i][j] = MF(P.jct_line + 12u * (uint32_t)i + 4u * (uint32_t)j);
  }
  P.jct_prev = r->jct_state;
  memcpy(r->jct_line, P.jct_saved, sizeof r->jct_line);
  if (!car_multi_sim()) { /* (the versus' junction vote, yt::CBranch: its state 1 not yet, 2 crossed, 3 decided; decided early, with no vote, when the goal is at the junction) */
    static uint32_t was;
    uint32_t now = M32(BRANCH_STATE) | (uint32_t)M8(BRANCH_EARLY) << 8;
    if (now != was && M32(BRANCH_PROC)) fprintf(stderr, "junction vote: state %u%s\n", now & 0xffu, now >> 8 ? " (decided early)" : "");
    was = now;
  }
  r->countdown = MF(P.info_race);
  r->time_left = MF(P.info_race + 4);
  r->remain = fmaxf(0.0f, MF(P.info_race + 0xc) * 0.001f);
  uint32_t st = M32(STATE);
  int was = r->state;
  r->play_state = (int)st;
  r->state = st >= 7 && st <= 8 ? CAR_RACE_GOAL : st >= 4 && st <= 6 ? CAR_RACE_TIME_UP : CAR_RACE_RUN;
  /* clRaceThread::race returns on clWorkSpace::getPlayState 8 (setGoal) or 6 (setTimeUp);
   * in the time attack GoalWait (7) gives way to Goal the next frame (Ck_GoalWait_2_Goal).
   * A story race also ends on 3 (Defeat) and 10 (Suspend: Ck_X_2_Suspend, the odometer past
   * the episode's distance at 0x9802a7c; clRaceThread::race fades out and returns). */
  r->over = st == 8 || st == 6 || st == 3 || st == 10;
  /* the arcade's total runs on after the time is up; the console's stops there */
  if (r->state != CAR_RACE_TIME_UP || was != CAR_RACE_TIME_UP) r->total = MF(P.info_race + 8);
  uint32_t tk = M32(TIME_KEEPER_PTR);
  int n = tk ? (int)M32(tk + TK_COUNT) : 0, next = tk ? (int)M32(tk + TK_NEXT) : 0;
  int section = next - 1;
  if (n > 1 && section > r->section && section < n - 1) /* a checkpoint passed (not the goal) */
    r->extended = MF(M32(tk + TK_EXTEND) + 4 * (uint32_t)(next - 1));
  r->sections = n - 1 < CAR_SECTIONS ? n - 1 : CAR_SECTIONS;
  r->section = section < 0 ? 0 : section;
  for (int k = 0; k < next && k <= CAR_SECTIONS; k++) r->split[k] = MF(M32(tk + TK_SPLIT) + 4 * (uint32_t)k);
  r->area = (int)M32(P.info_map);
  { /* CSeq::GetInfoMyCarPlace */
    uint32_t m = M32(MACHINE_PTR);
    r->place = m ? (int)M32(M32(m + 0x93cu)) : 0;
    r->place_at = m ? MF(m + 0x7b4u + 0x1bcu) - MF(m + 0x7b4u + 0x180u) : 0.0f;
  }
  r->next_area = (int)M32(P.info_map + 4);
  r->map_z = MF(P.info_map + 8);
  r->map_x = MF(P.info_map + 0xc);
  r->map_angle = MF(P.info_map + 0x10);
  r->sign = (int)M32(P.info_sign + 4);
  { /* GetMapText(EAreaId, float) 0x899f4d0 (a stub in the recompile): table 0x9778980 of
     * {area, text below, threshold, text at or above}, keyed by the CSlit's 0x1bc - 0x180 */
    uint32_t slit = M32(RCA(98028e4)) + 0x7b4u, row = RCA(9778980) + 16u * (uint32_t)r->area;
    float at = MF(slit + 0x1bc) - MF(slit + 0x180);
    r->map_text = r->area >= 0 && r->area < 75 ? (int)M32(MF(row + 8) > at ? row + 4 : row + 0xc) : 0;
  }
  /* clGoalLine::clLine::update: the goal's row while the race info has the goal ahead, the
   * checkpoint's whenever CSeq gives one */
  r->lines = 0;
  if (MF(P.info_race + 0xc) > 0.0f && (call(f_898f518, 2, P.lines, P.lines + 12) & 0xffu)) r->lines |= 1;
  if (call(f_898f6d4, 2, P.lines + 24, P.lines + 36) & 0xffu) r->lines |= 2;
  memcpy(r->line, VA(P.lines), sizeof r->line);
  if (P.ten_stage) {
    /* S2DInfoTenFight: +0 rivals beaten, +4.. the s each took, +0x84 s on the one now, +0x88
     * the rolling start's gear, +0x8c mm behind it (float), +0x90/+0x91 SwName, SwGear */
    memset(VA(P.info_ten), 0, 0xa0);
    call(f_8982be8, 1, P.info_ten);
    r->ten_beaten = (int)M32(P.info_ten);
    r->ten_rival = (int)M32(TEN_RIVAL_NO);
    for (int k = 0; k < 32; ++k) r->ten_time[k] = MF(P.info_ten + 4 + 4 * (uint32_t)k);
    r->ten_now = MF(P.info_ten + 0x84);
    r->ten_gear = (int)M32(P.info_ten + 0x88);
    r->ten_gap = MF(P.info_ten + 0x8c) * 0.001f;
    r->ten_sw_name = M8(P.info_ten + 0x90);
    r->ten_sw_gear = M8(P.info_ten + 0x91);
    uint32_t ci = M8(CUTIN_ON) ? M32(CUTIN_INFO) : 0;
    r->cut_char = ci ? (int)M32(ci + 0x4c) : -1;
    r->cut_start = ci && M8(ci + 0x50);
    r->cut_lose = ci && M8(ci + 0x51);
    r->ten_line_on = (call(f_8983e5c, 2, P.ten_line, P.ten_line + 12) & 0xffu) && st == 2;
    memcpy(r->ten_line, VA(P.ten_line), sizeof r->ten_line);
    /* all ten beaten (Goal): SPlayResult +0x14, CState::GetTenFightResult -> CTenSeq::GetResult
     * of the time left: 3 gold, 2 silver, 1 bronze (the workspace's TenResult, the card's) */
    if (st == 8 && !r->ten_medal) {
      call(f_898317c, 1, P.result);
      r->ten_medal = (int)M32(P.result + 0x14);
      r->won = r->ten_medal > 0; /* (clRaceThread::finiTen's clear; nothing said so for this mode, and app.c's medal and STAGE CLEAR ask for it: issue 125) */
    }
  }
  if (P.vs_race) {
    /* yt::CSeq::Get2DInfoBattle (clJoinConsole's getInfoJoinRank / getInfoJoinAdvantage): the
     * player's odometer (CMachine +0x970) less each link rival's (CLxRival: +8 on the road,
     * +0x240 its packet, +0x30 there the odometer; 0 while it is not on), mm; the rank counts
     * those ahead */
    uint32_t m = M32(MACHINE_PTR);
    float odo = m ? MF(m + 0x970u) : 0.0f;
    r->vs_rank = 0;
    for (int i = 0; i < CAR_OTHERS; ++i) {
      uint32_t lx = P.big ? i < P.vs_n ? big_lx(i) : 0u : i < CAR_RIVALS ? M32(LX_RIVALS + 4u * (uint32_t)i) : 0u;
      int gone = P.vs_race && i < P.vs_n && (link_gone >> P.vs[i].pcb & 1u);
      if (gone && lx) W8(lx + 8u, 0); /* (a machine that left: off the road for the game too, out of the ranking) */
      r->vs_on[i] = lx && i < P.vs_race && !gone;
      if (!r->vs_on[i]) continue;
      if (!car_multi_sim()) { /* (measuring: a rival that goes off the road and on again changes the ranking and the last stretch's call with it) */
        static int was_on[CAR_OTHERS], flips[CAR_OTHERS]; /* (0: not seen yet) */
        int on = 1 + (M8(lx + 8u) != 0);
        if (was_on[i] && on != was_on[i] && flips[i]++ < 40) NETLOG("versus rival %d on the road: %d -> %d (its odometer %.0f m, mine %.0f m)\n", i, was_on[i] - 1, on - 1, (double)(MF(M32(lx + 0x240u) + 0x30u) * 0.001f), (double)(odo * 0.001f));
        was_on[i] = on;
      }
      float d = odo - (M8(lx + 8u) ? MF(M32(lx + 0x240u) + 0x30u) : 0.0f);
      r->vs_gap[i] = d * 0.001f;
      if (d < 0.0f) r->vs_rank++;
    }
  }
  if (P.vs_race && (st == 3 || st == 6 || st == 8) && !r->vs_place) {
    /* a versus: SPlayResult +0 the place by the odometers (CState::Prep_Goal's ranking, 0 first;
     * the link's machines' from their finish packets), +0x10 whether the goal was reached */
    call(f_898317c, 1, P.result);
    r->vs_place = P.big ? big_place() : (int)M32(P.result) + 1;
    r->won = r->vs_place == 1;
  }
  if ((st == 3 || st == 6 || st == 8 || st == 10) && !r->title_log_on) {
    /* the run's log for the titles (yt::CTitle's, CSeq::GetPlayLog) once it is over: the
     * _TitleRunningLog_ judgeTitle hands youTitle::GetTitleList at _TitleData_ +0x384 */
    memset(VA(P.title_log), 0, CAR_TITLE_LOG);
    call(f_898332c, 1, P.title_log);
    memcpy(r->title_log, VA(P.title_log), CAR_TITLE_LOG);
    r->title_log_on = 1;
  }
  if (P.tg) {
    /* CSeq::Get2DInfoTarget (clTargetConsole's): +4 the player's odometer less the ghost's, mm; a win is finiTarget's, GetPlayResult's place 0 */
    if (!P.tg_over && (call(f_8982d44, 1, P.info_tg) & 0xff)) r->gap = MF(P.info_tg + 4) * 0.001f; /* (the finish's stays) */
    r->vs_on[0] = 1, r->vs_gap[0] = r->gap, r->vs_rank = r->gap < 0; /* (the versus' console shows it: hud_set_vs) */
    if (r->over) {
      if (!P.tg_over) {
        call(f_898317c, 1, P.result);
        r->won = st == 8 && M32(P.result) == 0;
      }
      if (++P.tg_over == 120) ghost_save(); /* (the run goes on past the goal line, so the ghost does too) */
    }
  }
  if (P.has_rival) {
    /* S2DInfoStory +0: mm (a float) the rival is behind (negative: ahead). At the end (states 3
     * Defeat, 6 TimeUp, 8 Goal) SPlayResult has the player's place by the odometers
     * (CState::Prep_Goal's ranking, 0 first) at +0 and whether the goal was reached at +0x10. */
    call(f_898287c, 1, P.info_story);
    r->gap = MF(P.info_story) * 0.001f;
    /* +4 a rival i's, +0xc + i whether it is there (CSeq: its car on the road and not out) */
    for (int i = 0; i < 3; ++i) {
      r->story_gap[i] = MF(P.info_story + 4 * i) * 0.001f;
      r->story_on[i] = M8(P.info_story + 0xc + i);
    }
    /* clRaceThread::finiStory: won = rank 0 && !TimeUp && !Retire. GetPlayResult only fills
     * the result for 3/6/8 (mask 0x148); on 10 (Suspend: the episode's distance run without a
     * Defeat) the workspace keeps initRace's rank 0, so surviving the distance is a win. */
    if (st == 10) r->won = 1;
    else if (st == 3 || st == 6) r->won = 0;
    else if (st == 8) {
      call(f_898317c, 1, P.result);
      r->won = M32(P.result) == 0;
    }
  }
}

int car_title_list(const unsigned char *data, int n, int out[3]) {
  /* the image holds youTitle's tables; it is in once any race has been */
  if (!rc_mem && rc_load_image(P.image) != 0) return 0;
  /* above the stack call() starts at: _TitleData_ there, then the 3 slots */
  uint32_t td = RC_STACK_TOP - 0x800, list = RC_STACK_TOP - 0x40;
  memset(VA(td), 0, 0x7c0);
  memcpy(VA(td), data, (size_t)(n < 0x7c0 ? n : 0x7c0));
  call(f_858d8e8, 2, td, list);
  int got = 0;
  for (int i = 0; i < 3; ++i) {
    out[i] = (int)M32(list + 4 * (uint32_t)i);
    got += out[i] != 0;
  }
  return got;
}

const char *car_jct_block_name(int id) {
  if (!rc_mem || id <= 0 || id >= CAR_JCT_BLOCKS) return NULL; /* (not P.ready: a story's movie is drawn before its race, and every board stayed up) */
  const char *name = (const char *)VA(M32(JCT_BLOCK_NAMES + 4 * (uint32_t)id));
  /* a few carry the scene file's prefix ("yazirushi_all:..."); no strchr in the patched SDK */
  for (const char *p = name; *p; ++p)
    if (*p == ':') return p + 1;
  return name;
}

/* What the traffic shows this frame: each car COtherGen has on the road and, in a versus, the
 * other machines' share (CLxOtherGen: they drive it, it comes in their packets, this machine
 * hits it), as CSeq::GetInfoOtherCarDisp asks one then the other. */
static void read_traffic(car_state *c) {
  /* In a versus the other machines' share of the traffic comes in their packets, and the cars of it stand still while the packets are held up (a stall, a run of lost ones) and then
   * jump metres to where they are, a stream of cars going stop and go. What is drawn goes on at the speed they had while they stand, and is drawn toward where they are, a quarter of the
   * way a step, when the packets come back (the hit code is not touched: this is the picture only). MT3DX_TSMOOTH=0 turns it off, for a comparison. Display units, 0.1 m. */
  static struct {
    float src[2], out[2], vel[2];
    int frozen;
  } T[CAR_TRAFFIC];
  static unsigned tseen, tnow; /* (the slots shown on the last step, on this one) */
  static int jumps, shown_jumps, steps, logged, ts_on = -1, on_road, came, most;
  static float jmax;
  if (ts_on < 0) ts_on = getenv("MT3DX_TSMOOTH") ? atoi(getenv("MT3DX_TSMOOTH")) != 0 : 1;
  c->n_traffic = 0;
  tnow = 0;
  for (int i = 0; P.gen && i < CAR_TRAFFIC; i++) {
    if (!(call(f_89825a8, 3, (uint32_t)(TRAFFIC_SLOT0 + i), P.disp, 0u) & 0xff)) continue;
    car_traffic *t = &c->traffic[c->n_traffic++];
    t->model = P.traffic_model[i];
    memcpy(t->body, VA(P.disp + 4), sizeof t->body);
    if (!P.vs_race || car_multi_sim()) continue;
    const float sx = t->body[12], sz = t->body[14];
    float ox = sx, oz = sz;
    if (tseen >> i & 1u) {
      const float dx = sx - T[i].src[0], dz = sz - T[i].src[1], d = sqrtf(dx * dx + dz * dz), v = sqrtf(T[i].vel[0] * T[i].vel[0] + T[i].vel[1] * T[i].vel[1]);
      if (d > 30.0f) { /* (3 m in a step: counted, as the source's own) */
        jumps++;
        if (d > jmax) jmax = d;
        if (logged++ < 80) NETLOG("versus traffic jump: slot %d moved %.1f m in one step (now %.0f %.0f)\n", i, (double)d * 0.1, (double)sx, (double)sz);
      }
      if (ts_on) {
        const float cx = T[i].out[0] + T[i].vel[0], cz = T[i].out[1] + T[i].vel[1]; /* (where it is drawn, gone on by its speed) */
        if (v > 2.0f && d < 0.15f * v && T[i].frozen < 24) { /* (it moved less than a seventh of what it does: held, not stopped; at most 0.4 s of that) */
          ox = cx, oz = cz;
          T[i].frozen++;
          T[i].vel[0] *= 0.98f, T[i].vel[1] *= 0.98f;
        } else {
          if (!T[i].frozen && d < 4.0f * v + 20.0f) T[i].vel[0] += 0.3f * (dx - T[i].vel[0]), T[i].vel[1] += 0.3f * (dz - T[i].vel[1]); /* (its speed, as it moves ordinarily) */
          const float ex = sx - cx, ez = sz - cz;
          if (ex * ex + ez * ez < 150.0f * 150.0f) ox = cx + 0.25f * ex, oz = cz + 0.25f * ez; /* (past 15 m it is another car, or a stall too long to bridge: no blend) */
          T[i].frozen = 0;
        }
        const float ddx = ox - T[i].out[0], ddz = oz - T[i].out[1];
        if (sqrtf(ddx * ddx + ddz * ddz) > 30.0f) shown_jumps++;
        t->body[12] = ox, t->body[14] = oz;
      } else {
        T[i].vel[0] = dx, T[i].vel[1] = dz;
      }
    } else {
      T[i].vel[0] = T[i].vel[1] = 0.0f, T[i].frozen = 0;
    }
    T[i].src[0] = sx, T[i].src[1] = sz, T[i].out[0] = ox, T[i].out[1] = oz;
    tnow |= 1u << i;
  }
  if (P.vs_race && !car_multi_sim()) {
    on_road += c->n_traffic, most = c->n_traffic > most ? c->n_traffic : most;
    for (unsigned s = tnow & ~tseen; s; s &= s - 1) came++;
    tseen = tnow;
    if (++steps >= 600) {
      if (jumps || shown_jumps) NETLOG("versus traffic: %d source jumps, %d drawn jumps (over 3 m in a step) in 600 steps; the largest source jump %.1f m\n", jumps, shown_jumps, (double)jmax * 0.1);
      NETLOG("versus traffic: %.1f cars on the road on average (most %d), %d came in 600 steps\n", (double)on_road / 600.0, most, came);
      steps = jumps = shown_jumps = on_road = came = most = 0, jmax = 0;
    }
  }
}

/* The traffic's engine sounds: what yt::COtherGen::CarReqSE (and CLxOtherGen's) hands yt::CSE::Ot_Req each frame, one yt::COtherSE a car on the road
 * (COtherGen: its count at +0xb8, a car's flag at +0x4a6c + i, its COtherSE at +0x6b8 + i x 0x618; CLxOtherGen: +0xd58, +0xd50 + i, +0x1ec + i x 0x234).
 * COtherSE: +0 where it is, +0xc its level, +0x10 its frequency, +0x18 its ECarType (COtherSE::Drive fills them: the port runs it). Ot_Req itself, a
 * stub here, is snd_step's: the voices, their level by distance and their side */
static void read_traffic_se(car_state *c) {
  c->n_tse = 0;
  /* (CLxOtherGen's pointer stands just before COtherGen's, in both builds: 0x9813890 / 0x9813894 in the Export) */
  static const struct { uint32_t ptr_off, count, flag, se, stride; int key0; } GENS[2] = { { 0, 0xb8, 0x4a6c, 0x6b8, 0x618, 0 },
                                                                                          { 4, 0xd58, 0xd50, 0x1ec, 0x234, 64 } };
  for (int g = 0; g < 2; ++g) {
    const uint32_t gen = M32(OTHER_GEN_PTR - GENS[g].ptr_off);
    if (!gen) continue;
    int n = (int)M32(gen + GENS[g].count);
    if (n > CAR_TRAFFIC_SE) n = CAR_TRAFFIC_SE;
    for (int i = 0; i < n && c->n_tse < 2 * CAR_TRAFFIC_SE; ++i) {
      if (!M8(gen + GENS[g].flag + (uint32_t)i)) continue;
      const uint32_t s = gen + GENS[g].se + (uint32_t)i * GENS[g].stride;
      c->tse[c->n_tse].key = GENS[g].key0 + i;
      for (int k = 0; k < 3; ++k) c->tse[c->n_tse].pos[k] = MF(s + 4u * (uint32_t)k);
      c->tse[c->n_tse].vol = MF(s + 0xc);
      c->tse[c->n_tse].hz = MF(s + 0x10);
      c->tse[c->n_tse].type = (int)M32(s + 0x18);
      c->n_tse++;
    }
  }
}

/* The oncoming lane's cars (nsCarDispManager::clOnComerCarManager::update, 0x89778d0): each id 0..5 CSeq::GetInfoOnComerDisp says is shown, its
 * model placed by the matrix it gives (SInfoOnComerDisp is that matrix, COnComerManager::GetInfoDisp's ConvMat). MT3DX_ONCOMER=0: none, for a comparison. */
static void read_oncomer(car_state *c) {
  static int on = -1;
  if (on < 0) on = getenv("MT3DX_ONCOMER") ? atoi(getenv("MT3DX_ONCOMER")) != 0 : 1;
  c->n_oncomer = 0;
  for (uint32_t id = 0; on && id < CAR_ONCOMER; ++id) { /* (CSeq::GetInfoOnComerDisp looks for its manager itself: a course without the lane has none) */
    if (!(call(f_8982630, 2, id, P.disp) & 0xff)) continue;
    car_traffic *t = &c->oncomer[c->n_oncomer++];
    t->model = P.oncomer_model[id], t->id = (int)id;
    memcpy(t->body, VA(P.disp), sizeof t->body);
    const float dx = t->body[12] - c->body[12], dy = t->body[13] - c->body[13], dz = t->body[14] - c->body[14];
    t->lamp = oncomer_lamp(id, sqrtf(dx * dx + dy * dy + dz * dz));
  }
  { /* MT3DX_ONCDBG=1: how many there are and the nearest, when the count changes (t: the clock since the program started, as MT3DX_SHOT's) */
    static int logged = -1, dbg = -1;
    if (dbg < 0) dbg = getenv("MT3DX_ONCDBG") != NULL;
    if (dbg && c->n_oncomer != logged) {
      float best = 1e9f, along = 0.0f; /* (the nearest one, m, and how far it is along the car's z axis) */
      for (int i = 0; i < c->n_oncomer; ++i) {
        const float dx = c->oncomer[i].body[12] - c->body[12], dz = c->oncomer[i].body[14] - c->body[14], d = sqrtf(dx * dx + dz * dz) * 0.1f;
        if (d < best) best = d, along = (dx * c->body[8] + dz * c->body[10]) * 0.1f;
      }
      logged = c->n_oncomer;
      fprintf(stderr, "oncoming: t %.2f %d cars, the nearest %.0f m (%.0f m along the car's z)\n", (double)clock() / CLOCKS_PER_SEC, logged, (double)best, (double)along);
    }
  }
}

static void rival_map(car_state *c);
static void read_rival(car_state *c);
static int unseen; /* car_unseen */
void car_unseen(int on) { unseen = on; }
/* what is on the road round the car, for the picture and the sound */
static void read_others(car_state *c) {
  read_jct_blocks(c);
  read_traffic(c);
  read_traffic_se(c);
  read_oncomer(c);
  if ((LAB.active && LAB.no_traffic) || P.cmap_on || (P.freeroam_unchained && P.roam_no_traffic)) {
    c->n_traffic = 0;
    c->n_oncomer = 0; /* (the oncoming lane's cars are only drawn: none is on the player's carriageway) */
  }
  read_rival(c);
}
void car_look_round(car_state *c) { read_others(c), rival_map(c); }
/* The rivals (CSeq::GetInfoRivalCarDisp, rivals 1..): off the road (out of reach) it says so. */
static void read_rival(car_state *c) {
  for (int i = 0; i < CAR_OTHERS; ++i) {
    c->rival_shown[i] = (i < P.n_rival || i < P.vs_race || (P.ten_stage && i == 0)) && ((P.big ? big_disp(i) : call(f_8983488, 3, (uint32_t)i + 1u, P.disp, P.eff)) & 0xff);
    if (P.vs_race && i < P.vs_n && (link_gone >> P.vs[i].pcb & 1u)) c->rival_shown[i] = 0; /* (a machine that left: its car off the road) */
    c->rival_effect[i].spark = 0;
    if (c->rival_shown[i]) {
      read_effect(&c->rival_effect[i]);
      memcpy(c->rival_body[i], VA(P.disp + 4), sizeof c->rival_body[i]);
      read_tyres(c->rival_tyre[i], c->rival_tyre_rot[i]);
      c->rival_brake[i] = M8(P.disp + 0x144);
      c->rival_spot[i] = M8(P.disp + 0x146) == 1;
      if (P.vs_race && i < P.vs_n) c->rival_spot[i] = !net_flash_of(P.vs[i].pcb); /* (a machine's own headlights as it sends them: the rival code shows them always) */
      if (P.vs_race && i < P.vs_n && !car_multi_sim()) { /* (measuring: the shown car's step against the last one's: a jerk of more than 0.6 m is a jump the player sees) */
        static float rp_[CAR_OTHERS][3], rd_[CAR_OTHERS][3];
        static int rok[CAR_OTHERS], rlog_, rjumps[CAR_OTHERS], rsteps, rtotal;
        static float rmax[CAR_OTHERS];
        const float *b = c->rival_body[i];
        float d[3] = { b[12] - rp_[i][0], 0.0f, b[14] - rp_[i][2] };
        if (rok[i] == 2) {
          float jx = d[0] - rd_[i][0], jz = d[2] - rd_[i][2], j = sqrtf(jx * jx + jz * jz);
          if (j > 5.0f && rtotal > 900) {
            rjumps[i]++;
            if (j > rmax[i]) rmax[i] = j;
            if (rlog_++ < 100) NETLOG("versus rival jump: pcb %d jerked %.2f m in one step (step %.2f, was %.2f)\n", P.vs[i].pcb, (double)j * 0.1, (double)sqrtf(d[0] * d[0] + d[2] * d[2]) * 0.1, (double)sqrtf(rd_[i][0] * rd_[i][0] + rd_[i][2] * rd_[i][2]));
          }
        }
        rd_[i][0] = d[0], rd_[i][2] = d[2], rp_[i][0] = b[12], rp_[i][2] = b[14];
        if (rok[i] < 2) rok[i]++;
        if (i == 0 && (rtotal++, ++rsteps >= 600)) {
          for (int k = 0; k < CAR_OTHERS; ++k)
            if (rjumps[k]) NETLOG("versus rival: slot %d: %d jerks over 600 steps, the largest %.2f m\n", k, rjumps[k], (double)rmax[k] * 0.1);
          memset(rjumps, 0, sizeof rjumps), memset(rmax, 0, sizeof rmax), rsteps = 0;
        }
      }
    }
  }
}

/* The rivals on the minimap (car_icon's arrows: a ghost battle's ghost the green one, the others the arcade's pink, issue 152): Get2DInfoMap's place is
 * the machine's times a scale, so a rival's is its car's place times the scale that turns the player's car's place into the player's; its heading the
 * way it moved on the map. Only while its car is near enough to be drawn (read_rival), which the minimap's few hundred metres are within. */
static void rival_map(car_state *c) {
  car_race *r = &c->race;
  static float k;
  const float *B = c->body;
  if (fabsf(B[12]) > 200.0f) k = r->map_x / B[12];
  else if (fabsf(B[14]) > 200.0f) k = r->map_z / B[14];
  /* its heading: the way it moved on the map (the arrow's tip along -sin, -cos of the angle, as the player's), kept while it stands */
  float *px = P.rmap_x, *pz = P.rmap_z; /* (in P: split-screen has one a seat) */
  int *had = P.rmap_had;
  for (int i = 0; i < CAR_OTHERS; ++i) {
    const float *G = c->rival_body[i];
    r->rival_map[i] = c->rival_shown[i] && k != 0.0f;
    if (!r->rival_map[i]) {
      had[i] = 0;
      continue;
    }
    const float x = k * G[12], z = k * G[14], dx = x - px[i], dz = z - pz[i];
    if (!had[i] || dx * dx + dz * dz > 4.0f) {
      if (had[i]) r->rival_map_angle[i] = atan2f(-dx, -dz);
      else r->rival_map_angle[i] = r->map_angle;
      px[i] = x, pz[i] = z, had[i] = 1;
    }
    r->rival_map_x[i] = x, r->rival_map_z[i] = z;
  }
  r->ghost_map = P.tg && r->rival_map[0];
  const float *G = c->rival_body[0];
  if (!r->ghost_map) return;
  static int logged;
  if (getenv("MT3DX_GHOST_MAPLOG") && logged++ % 60 == 0)
    fprintf(stderr, "ghost map: ghost heading %.2f %.2f me %.2f %.2f; scale %.4f me %.0f %.0f ghost %.0f %.0f apart %.0f gap %.1f m; me yaw %.2f map angle %.2f\n", (double)-sinf(r->rival_map_angle[0]), (double)-cosf(r->rival_map_angle[0]), (double)-sinf(r->map_angle), (double)-cosf(r->map_angle), (double)k, (double)B[12], (double)B[14], (double)G[12], (double)G[14],
            (double)hypotf(G[12] - B[12], G[14] - B[14]), (double)r->gap, (double)atan2f(B[8], B[10]), (double)r->map_angle);
}

/* The realtime movies: clRaceThread::initStory makes a clMovieSystem (0x1c1fc bytes) and Inits
 * it with the movie, the player's car and the rivals'; its CMovieEditWraps runs CSeq in its
 * movie mode, each car a yt::CGhost driven along its recorded trail (data/rtmovie/trail). Each
 * frame clRaceThread::race runs CSeq::Exec, then UpDate(frame), GetRTMovieCamera and
 * GetRTMovieCarDisp for cars 0..3; the frame goes on by 1 up to the length Init gave. */
#define MOVIE_SYSTEM_SIZE 0x1c1fcu
static uint32_t movie;

float car_movie_start(car_state *c, int id, const car_spec *player, const car_rival *rivals, int n) {
  cmapphys_detach();
  P.ready = 0;
#ifndef FURA_LITE
  memset(&P.og, 0, sizeof P.og);
#endif
  movie = 0;
  if (rc_load_image(P.image) != 0) return 0;
  rc_reset_heap();
  P.spec = player ? *player : CAR_SPEC_FD3S;
  car_set_rivals(rivals, n);
  rc_on_hook = on_hook;
  rc_on_other_setup = on_other_setup;
  rc_on_oncomer_setup = on_oncomer_setup;
  P.ten_stage = 0;
  uint32_t rival_type[CAR_RIVALS] = { 0 };
  for (int i = 0; i < P.n_rival; ++i) rival_type[i] = P.rival[i].type;
  uint32_t ms = rc_alloc(MOVIE_SYSTEM_SIZE);
  call(f_89fe784, 2, ms, 1u);
  call(f_89fd9d0, 6, ms, (uint32_t)id, P.spec.type, rival_type[0], rival_type[1], rival_type[2]);
  float len = (float)ST(0);
  fpop();
  call(f_89a2584, 1, fbits(1.0f / 60.0f));
  call(f_89a2548, 1, fbits(1.0f));
  P.m = M32(MACHINE_PTR);
  P.gen = M32(OTHER_GEN_PTR);
  P.gin = rc_alloc(0x40);
  P.gin_ptr = rc_alloc(4);
  W32(P.gin_ptr, P.gin);
  W32(P.gin + 0x14, 0xffffffffu);
  P.disp = rc_alloc(0x260);
  P.cam = rc_alloc(0x100);
  P.mirror = 0;
  movie = ms;
  memset(c, 0, sizeof *c);
  return len;
}

int car_movie_update(car_state *c, float frame) {
  if (!movie) return 0;
  call(f_8983f64, 1, P.gin_ptr);
  call(f_89fe890, 2, movie, fbits(frame));
  if (call(f_89fde9c, 2, movie, P.cam) & 0xff) {
    memcpy(c->cam_view, VA(P.cam), sizeof c->cam_view);
    const float *V = c->cam_view;
    for (int j = 0; j < 3; j++) c->cam_pos[j] = -(V[12] * V[4 * j] + V[13] * V[4 * j + 1] + V[14] * V[4 * j + 2]);
    c->cam_fov = MF(P.cam + 0x40);
    c->cam_near = MF(P.cam + 0x44);
    c->cam_blur = 0;
  }
  int shown = 0;
  for (int i = 0; i <= CAR_RIVALS; ++i) {
    int on = call(f_89fdfe8, 3, movie, (uint32_t)i, P.disp) & 0xff;
    shown |= on << i;
    if (!i) {
      if (!on) continue;
      memcpy(c->body, VA(P.disp + 4), sizeof c->body);
      read_tyres(c->tyre, c->tyre_rot);
      c->brake = M8(P.disp + 0x144);
      c->spot = M8(P.disp + 0x146) == 1;
      for (int j = 0; j < 3; j++) c->pos[j] = c->body[12 + j];
      continue;
    }
    c->rival_shown[i - 1] = on;
    if (on) {
      memcpy(c->rival_body[i - 1], VA(P.disp + 4), sizeof c->rival_body[i - 1]);
      read_tyres(c->rival_tyre[i - 1], c->rival_tyre_rot[i - 1]);
      c->rival_brake[i - 1] = M8(P.disp + 0x144);
      c->rival_spot[i - 1] = M8(P.disp + 0x146) == 1;
    }
  }
  c->n_traffic = 0, c->n_oncomer = 0;
  return shown;
}

void car_movie_end(void) { movie = 0; }

/* Cut::clCutIn (0x14b4 bytes): the ctor, Init(select, loop), Update */
#define CUTIN_SIZE 0x14b4u
static uint32_t cutin;
static car_cutin_cb cutin_cb;

static void on_cutin_speak(uint32_t pos, uint32_t tag, int flash, int x) {
  /* tag_SCatinDisp: eChar, expression, the line's anime, the flash's, the string (rc_utf8_line's) */
  uint32_t str = M32(tag + 0x10);
  int row = str ? (int)M32(str) - 1 : -1;
  if (cutin_cb.speak && row >= 0)
    cutin_cb.speak((int)pos, row, (int)M32(tag + 8), (int)M32(tag + 0xc), flash & 0xff, x);
}

static void on_cutin_end(uint32_t pos) {
  if (cutin_cb.end) cutin_cb.end((int)pos);
}

const char *car_cutin_start(int select, int loop, const car_cutin_cb *cb) {
  cutin = 0;
  if (!P.ready || select < 0) return NULL;
  cutin_cb = *cb;
  rc_on_cutin_speak = on_cutin_speak;
  rc_on_cutin_end = on_cutin_end;
  rc_cutin_mode = 2;
  rc_cutin_lines = 0;
  rc_last_path[0] = 0;
  uint32_t c = rc_alloc(CUTIN_SIZE);
  call(f_85b15a8, 1, c);
  /* Init sets up only before the race's CSeq::Init (GetCutInInfoPt still none); its mode
   * (+0: 2 the story's) back to 0 when the file could not be read */
  uint8_t on = M8(CUTIN_ON);
  *(uint8_t *)VA(CUTIN_ON) = 0;
  call(f_85b16a4, 3, c, (uint32_t)select, (uint32_t)loop);
  *(uint8_t *)VA(CUTIN_ON) = on;
  if (M32(c) != 2 || !rc_last_path[0]) return NULL;
  cutin = c;
  const char *slash = strrchr(rc_last_path, '/');
  return slash ? slash + 1 : rc_last_path;
}

void car_cutin_update(void) {
  if (cutin && P.ready) call(f_85b3754, 1, cutin);
}

void car_cutin_stop(void) { cutin = 0; }

/* yt::CSeq::End (clRaceThread::finiStory's): among the rest it saves the race's yt::SCarryover
 * (rc_runtime keeps /tmp/ytCarryover.txt in memory), which the next race of an episode whose
 * series carries over (ytConfigStory's Suspend_Carryover ... true: the B races) starts from */
void car_story_end(int first) {
  if (first) rc_carry_clear();
  else if (P.ready && P.has_rival) call(f_8986878, 0);
}

/* The top bar's reset key (a port extra: the arcade has no such key): the car put back on the
 * road where it is, facing the course in the start's lane, the way CSeq::Exec's 10-in-a-row
 * warp places it (0x898644c: yt::CSlit::GetFirstPoint at an odometer reading and a lateral
 * offset, CSeq::StartOfsAry[1] the start's; yt::CMachine::SetFirstPos, which sets the body,
 * the tyres, the gear for the speed, the hit and the camera effects, its speed the warp's
 * 120 km/h at most here, the car's own forward speed below that). */
#define START_OFS RCA(9802920)     /* yt::CSeq::StartOfsAry: [1] the start's lateral offset */
#define WARP_SPEED 33333.333f    /* SetFirstPos's speed for the warp (mm/s: 120 km/h) */
/* the gear that is in, 0 neutral: the real one of a car with its own gears (owngears.h); and a gear put in without a shift */
static int gear_in(void) {
#ifndef FURA_LITE
  if (P.og.own.n) return og_gear(&P.og, P.m + M_ENGINE);
#endif
  return (int)M32(P.m + M_ENGINE + 0x3c);
}
static void gear_put(int g) {
#ifndef FURA_LITE
  if (P.og.own.n) { og_put(&P.og, P.m + M_ENGINE, g); return; }
#endif
  W32(P.m + M_ENGINE + 0x3c, (uint32_t)g);
}

static int hits; /* car_hits */
#define SPARK_CLEAR 30 /* frames without the scrape before its next start is a hit */
void car_hits(int on) { hits = on != 0; }

void car_reset(car_state *c) {
  if (!P.ready) return;
  c->vel_ok = 0; /* (the warp is no hit) */
  uint32_t slit = P.m + 0x7b4u;
  float odo = MF(slit + 0x1bc), speed = fminf(fmaxf(c->speed * 1000.0f, 0.0f), getenv("MT3DX_WARPKEEP") ? 1e9f : WARP_SPEED); /* (MT3DX_WARPKEEP: the car's own speed, as a cutscene's restart keeps it) */
  call(f_89c50c0, 4, P.first_pt, slit, fbits(odo), M32(START_OFS + 4));
  call(f_89ba05c, 3, P.m, P.first_pt, fbits(speed));
#ifndef FURA_LITE
  if (P.og.own.n) og_after(&P.og, P.m + M_ENGINE, speed);
#endif
  if (P.manual) { /* the lever to the gear SetFirstPos chose (CTransmission::SetFirst) */
    int g = gear_in();
    P.lever = g < 1 ? 0 : g - 1 > P.top_lever ? P.top_lever : g - 1;
  }
  read_body(c); /* car_update's displacement from here */
  c->steer = 0;
}

/* The play style's loggers (yt::CWallLogger and yt::CHitLogger, made in CSeq::Init and driven every frame by CSeq::Exec, whose recompiled calls are stubs):
 * - walls (Drive 0x89b5680 on the machine's course contact record, +0xd4): each new contact (+0 set, +1 last frame's clear) once, its impact speed into
 *   the wall (+0x3c, mm/s) summed; GetPlayStyle 0x89b56d4: rough over 300000 or 30 contacts, average from 20000 or over 6, else smooth;
 * - cars (Drive 0x89b5770 on the car contact record, +0x90, with the velocity +0xab0 and the direction +0xa0c): a frame of contact with an id up to 3,
 *   above 10 m/s, adds the speed lost along the car's way times 0.2 + 0.8 |the hit's direction . the car's|; a contact ends 10 frames after its last such
 *   frame and counts 2500 at most; GetPlayStyle 0x89b56a8: cool under 3500, average under 7500, else wild. */
static struct { float wsum; int wn; int frame, last, type; float acc, total; } PS;
static void ps_reset(void) { memset(&PS, 0, sizeof PS), PS.type = 0x7fff; }
static void ps_drive(void) {
  const uint32_t w = P.m + 0xd4u, h = P.m + 0x90u;
  if (M8(w) && !M8(w + 1u)) PS.wsum += MF(w + 0x3cu), PS.wn++;
  ++PS.frame;
  if (M8(h) && (int32_t)M32(h + 4u) <= 3 && (int32_t)M32(h + 4u) <= PS.type) {
    const float v[3] = { MF(P.m + 0xab0u), MF(P.m + 0xab4u), MF(P.m + 0xab8u) }, d[3] = { MF(h + 0x30u), MF(h + 0x34u), MF(h + 0x38u) };
    const float s = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), imp = MF(h + 0x3cu);
    if (s > 10000.0f) {
      const float dot = (v[0] * d[0] + v[1] * d[1] + v[2] * d[2]) / s, lost = dot > 0.0f ? 0.0f : -dot;
      float along = 0.0f;
      if (imp > 0.01f) along = (d[0] * MF(P.m + 0xa0cu) + d[1] * MF(P.m + 0xa10u) + d[2] * MF(P.m + 0xa14u)) / imp;
      PS.acc += lost * (0.2f + 0.8f * fabsf(along));
      PS.last = PS.frame;
      PS.type = (int32_t)M32(h + 4u);
    }
  }
  if (PS.frame - PS.last == 10) PS.total += PS.acc <= 2500.0f ? fmaxf(PS.acc, 0.0f) : 2500.0f, PS.acc = 0.0f, PS.type = 0x7fff;
}
void car_play_style(int *cool_wild, int *smooth_rough) {
  const int hit = PS.total < 3500.0f ? -1 : PS.total < 7500.0f ? 0 : 1, wall = PS.wsum > 300000.0f || PS.wn > 30 ? 1 : PS.wsum >= 20000.0f || PS.wn > 6 ? 0 : -1;
  *cool_wild = 3 - 3 * hit, *smooth_rough = 3 - 3 * wall;
  fprintf(stderr, "play style: car contacts %.0f (%s), walls %d for %.0f (%s)\n", (double)PS.total, hit < 0 ? "cool" : hit ? "wild" : "average", PS.wn, (double)PS.wsum,
          wall < 0 ? "smooth" : wall ? "rough" : "average");
}

static void first_frame(car_state *c) {
  memset(c, 0, sizeof *c);
  ps_reset();
  /* the tyres' radii (STireDimension's, mm) in display units: the player's, then the rivals' */
  c->tyre_radius[0] = P.spec.tyres[1] * 0.01f;
  for (int i = 0; i < CAR_OTHERS; ++i)
    c->tyre_radius[1 + i] = (P.vs_on && i < P.vs_n ? P.vs[i].tyres[1] : i < P.n_rival ? P.rival[i].tyres[1] : 0.0f) * 0.01f;
  /* the rolling start is at about 120 km/h: second gear */
  P.lever = 1;
  read_body(c);
  read_camera(c);
  read_jct_blocks(c);
  read_traffic(c);
  read_traffic_se(c);
  read_oncomer(c);
  if (LAB.active && LAB.no_traffic) {
    c->n_traffic = 0;
    c->n_oncomer = 0;
  }
  read_rival(c);
  if (P.route_fix) { /* a Tier A route: the stage's own checkpoints are for its own length, so the goal would come as a TIME EXTEND at the route's end and the race run on */
    uint32_t tk = M32(TIME_KEEPER_PTR);
    int n = tk ? (int)M32(tk + TK_COUNT) : 0;
    for (int k = 1; k < n; ++k) WF(M32(tk + TK_ODO) + 4u * (uint32_t)k, P.custom_start_m * 1000.0f + P.custom_len_m * 1000.0f * (float)k / (float)(n - 1));
    P.route_fix = 0;
  }
#ifdef WMMT_EGL
  if (getenv("WMMT_TA_GOAL")) { /* test: the checkpoints and the goal (car_start) within this many m */
    uint32_t tk = M32(TIME_KEEPER_PTR);
    int n = tk ? (int)M32(tk + TK_COUNT) : 0;
    float len = 1000.0f * (float)atof(getenv("WMMT_TA_GOAL"));
    for (int k = 1; k < n; ++k) WF(M32(tk + TK_ODO) + 4u * (uint32_t)k, COURSES[P.course].dist + len * (float)k / (float)(n - 1));
  }
  if (getenv("WMMT_TA_TIME")) WF(RCA(9802a6c), (float)atof(getenv("WMMT_TA_TIME"))); /* test: the time to start with */
#endif
  if (vs_time_km > 13) { /* a versus' time: the arcade's 360 s are for its 13 km (a 20 km race at full pace ran out); the same pace for the km chosen */
    const float t = 360.0f * vs_time_km / 13.0f;
    WF(RCA(9802a6c), t);
    fprintf(stderr, "versus: %d km, the time to start with %.0f s (the arcade's 360 is for 13)\n", (int)vs_time_km, (double)t);
  }
  if (timer_off) WF(RCA(9802a6c), 999.0f), fprintf(stderr, "race: TIME LIMIT off: the time held at 999\n");
  read_race(&c->race);
  if (P.freeroam_unchained || P.cmap_on) c->race.jct_state = 0, c->race.sign = 0; /* (Open Roam: no route, so no route signs: they point the wrong way once the car turns round) */
  if (P.cmap_on) {
    c->race.extended = 0.0f;
    c->race.lines = 0;
  }
  c->manual = P.manual;
  c->race.ghost_map = 0;
  memset(c->race.rival_map, 0, sizeof c->race.rival_map);
  c->gear = P.manual ? 2 : 1;
#ifndef FURA_LITE
  if (P.spec.own_gears > 0) {
    og_start(&P.og, P.m + M_ENGINE, P.spec.own_gears, MF(P.m + M_SPEED));
    P.top_lever = P.og.own.n - 1;
  }
#endif
  c->own_gears = P.spec.own_gears;
  { /* the gear SetFirstPos chose (CTransmission::SetFirst): the one the countdown asks for */
    int g = gear_in();
    if (P.spec.gears <= 5 && g > 2 && !P.spec.own_gears) g = 2; /* (3rd is out of the power band of a 4 or 5 speed car: the rolling start asks for 2nd) */
    c->start_gear = g >= 1 && g <= 10 ? g : 2;
    if (P.manual) P.lever = c->start_gear - 1 > P.top_lever ? P.top_lever : c->start_gear - 1; /* (the lever starts where the engine's gear is: no shift of its own at the start) */
    if (getenv("MT3DX_LOG")) fprintf(stderr, "start gear: engine says %d, shown %d\n", g, c->start_gear);
  }
  c->on_ground = 1;
}

void car_set_manual(car_state *c, int manual) {
  P.manual = manual != 0;
  c->manual = P.manual;
  if (!P.ready) return;
  /* the flag CTransmission::TransOn reads every frame (a reset starts with P.manual's) */
  W32(P.m + M_ENGINE + 0x34, P.manual ? 0u : 1u);
  /* the lever takes over from the gear the automatic was in */
  if (P.manual) {
    int g = gear_in();
    P.lever = g < 1 ? 0 : g - 1 > P.top_lever ? P.top_lever : g - 1;
  }
}

float car_kmh(const car_state *c) { return fabsf(c->speed) * 3.6f; }

/* car_phys: CMachine's tyre input (+0xaf8: CAngle at +0, the slip ratio at +4 of the 12 bytes' second word, the load at +8, as CTire::GetTireInput
 * returns them), the suspension's load ratio (+0xae4), and the tyre (+0x2b4) asked again for its forces at that input and over every slip angle */
#define M_TIRE_INPUT 0xaf8u
#define M_LOAD_RATIO 0xae4u
#define M_TIRE 0x2b4u
#define M_SIM_IN 0xb04u /* the CIOBase copy PreDrive makes: wheel (+ to the left), gas, brake */
static int phys_dbg;
void car_phys_debug(int on) { phys_dbg = on != 0; }

static void read_phys(car_state *c, const float v[3], const float pv[3], int have_prev) {
  car_phys *p = &c->phys;
  const float *M = c->body;
  p->fwd = c->speed;
  p->lat = -(v[0] * M[0] + v[1] * M[1] + v[2] * M[2]); /* the body's +x is the car's left */
  p->slip_body = fabsf(p->fwd) > 1.0f ? atan2f(p->lat, fabsf(p->fwd)) : 0.0f;
  static float last_yaw;
  float dy = c->yaw - last_yaw;
  if (!isfinite(dy)) dy = 0.0f; /* (the loops below must end) */
  while (dy > 3.14159265f) dy -= 6.2831853f;
  while (dy < -3.14159265f) dy += 6.2831853f;
  last_yaw = c->yaw;
  p->yaw_rate = have_prev ? -dy * 60.0f : 0.0f; /* the heading grows turning left */
  if (have_prev) {
    float a[3] = { (v[0] - pv[0]) * 60.0f, (v[1] - pv[1]) * 60.0f, (v[2] - pv[2]) * 60.0f };
    float gl = (a[0] * M[8] + a[1] * M[9] + a[2] * M[10]) / 9.81f;
    float gs = -(a[0] * M[0] + a[1] * M[1] + a[2] * M[2]) / 9.81f;
    p->g_long += (gl - p->g_long) * 0.35f;
    p->g_lat += (gs - p->g_lat) * 0.35f;
  }
  p->tyre_angle = (float)(int16_t)M16(P.m + M_TIRE_INPUT) * (3.14159265f / 32768.0f);
  p->tyre_ratio = MF(P.m + M_TIRE_INPUT + 4);
  p->tyre_load = MF(P.m + M_TIRE_INPUT + 8);
  p->load_ratio = MF(P.m + M_LOAD_RATIO);
  p->in_steer = -MF(P.m + M_SIM_IN), p->in_gas = MF(P.m + M_SIM_IN + 4), p->in_brake = MF(P.m + M_SIM_IN + 8);
  if (phys_dbg) {
    /* above the stack call() starts at (as car_title_list's): the 12-byte result and a copy of the input to turn */
    uint32_t out = RC_STACK_TOP - 0x100, in2 = RC_STACK_TOP - 0xe0;
    call(f_89ce5a4, 3, out, P.m + M_TIRE, P.m + M_TIRE_INPUT);
    p->f_lat = MF(out), p->f_long = MF(out + 8);
    memcpy(VA(in2), VA(P.m + M_TIRE_INPUT), 12);
    float pa = 0, pb = 0, pang = 0;
    uint32_t ang0 = M32(in2) & 0xffffu;
    for (int k = 0; k <= 32; ++k) { /* the sideways force over every slip angle, 0 .. 90 degrees (a CAngle: 32768 is pi), at this slip ratio */
      W32(in2, (M32(in2) & ~0xffffu) | (uint32_t)(k * 512));
      call(f_89ce5a4, 3, out, P.m + M_TIRE, in2);
      float fa = fabsf(MF(out));
      if (fa > pa) pa = fa, pang = (float)(k * 512) * (3.14159265f / 32768.0f);
    }
    W32(in2, (M32(in2) & ~0xffffu) | ang0);
    for (int k = -32; k <= 32; ++k) { /* the force along the car over every slip ratio, -1 .. 1, at this slip angle */
      WF(in2 + 4, (float)k / 32.0f);
      call(f_89ce5a4, 3, out, P.m + M_TIRE, in2);
      pb = fmaxf(pb, fabsf(MF(out + 8)));
    }
    p->peak_lat = pa, p->peak_long = pb, p->peak_angle = pang;
  }
  static int logged = -1, n;
  if (logged < 0) logged = getenv("MT3DX_PHYSLOG") != NULL; /* tests: a line every 6th frame, to stderr */
  if (logged && ++n % 6 == 0)
    fprintf(stderr, "phys steer %+.2f kmh %.0f fwd %.1f lat %+.2f slip %+.1f yaw %+.1f g %+.2f %+.2f tyre %+.1f ratio %+.3f load %.0f sus %.2f side %+.0f/%.0f long %+.0f/%.0f gin %+.2f io %+.3f %+.3f %+.3f\n",
            c->steer, fabsf(p->fwd) * 3.6f, p->fwd, p->lat, p->slip_body * 57.2958f, p->yaw_rate * 57.2958f, p->g_lat, p->g_long,
            p->tyre_angle * 57.2958f, p->tyre_ratio, p->tyre_load, p->load_ratio, p->f_lat, p->peak_lat, p->f_long, p->peak_long, MF(P.gin), MF(P.m + 0xb04), MF(P.m + 0xb08), MF(P.m + 0xb0c));
}

static int filt_on, filt_smooth, filt_counter, btn_steer = 10, touch_steer = 10, touch_curve, auto_center;
void car_set_button_steer(int v) { btn_steer = v < 1 ? 1 : v > 10 ? 10 : v; }
void car_set_touch_steer(int speed, int curve) {
  touch_steer = speed < 1 ? 1 : speed > 10 ? 10 : speed;
  touch_curve = curve < 0 ? 0 : curve > 10 ? 10 : curve;
}
void car_set_auto_center(int level) { auto_center = level < 0 ? 0 : level > 10 ? 10 : level; }
void car_set_filter(int on, int smooth, int counter) {
  filt_on = on != 0;
  filt_smooth = smooth < 0 ? 0 : smooth > 20 ? 20 : smooth;
  filt_counter = counter < 0 ? 0 : counter > 20 ? 20 : counter;
}

static uint16_t road_phi_ahead(float ahead_mm);
static float phi_diff_rad(uint16_t a, uint16_t b);

/* Experimental Lab: dynamically scale 2D collision polygons & broad-phase radii in yt::CHitDriver
 * for the player car (LAB.car_scale) and all rival / traffic cars (LAB.traffic_scale).
 * Uses a pre-allocated 64 * 0x48 byte pool (never calls rc_alloc mid-race!) and caps hitbox growth
 * at 1.55x so giant cars never pinch both guardrails simultaneously on narrow 2-lane Osaka/Hakone roads. */
static void lab_sync_hitboxes(void) {
  if (!P.ready || !P.lab_hb_pool) return;
  uint32_t drv = M32(RCA(98028dc) - 4u); /* yt::CHitDriver* (0x98138d8 Export, 0x98028d8 Japan) */
  if (!drv) return;
  if (!LAB.active || (LAB.car_scale == 1.0f && LAB.traffic_scale == 1.0f)) {
    for (int i = 0; i < P.lab_hb_n; ++i) {
      if (P.lab_hb[i].hit && P.lab_hb[i].orig_poly) W32(P.lab_hb[i].hit + 0x88u, P.lab_hb[i].orig_poly);
    }
    P.lab_hb_n = 0;
    return;
  }
  uint32_t list = M32(drv);
  int cnt = (int)M32(drv + 8u);
  if (!list || cnt <= 0) return;
  if (cnt > 64) cnt = 64;
  uint32_t player_hit = P.m + 0x90u;
  for (int i = 0; i < cnt; ++i) {
    uint32_t h = M32(list + (uint32_t)i * 4u);
    if (!h) continue;
    float sc = (h == player_hit) ? LAB.car_scale : LAB.traffic_scale;
    if (sc > 1.55f) sc = 1.55f; /* prevent double-guardrail pinch NaN on narrow 2-lane curves */
    if (sc < 0.30f) sc = 0.30f;
    uint32_t cur_poly = M32(h + 0x88u);
    if (!cur_poly) continue;
    int idx = -1;
    for (int j = 0; j < P.lab_hb_n; ++j) {
      if (P.lab_hb[j].hit == h) { idx = j; break; }
    }
    if (idx >= 0 && P.lab_hb[idx].scaled_poly == cur_poly && fabsf(P.lab_hb[idx].scale - sc) < 1e-4f) continue;
    uint32_t orig_poly = (idx >= 0 && cur_poly == P.lab_hb[idx].scaled_poly) ? P.lab_hb[idx].orig_poly : cur_poly;
    int nv = (int)M32(orig_poly + 0x40u);
    float orig_r = MF(orig_poly + 0x44u);
    if (nv <= 0 || nv > 8 || !(orig_r > 50.0f && orig_r < 25000.0f)) continue;
    if (sc == 1.0f) {
      W32(h + 0x88u, orig_poly);
      if (idx >= 0) P.lab_hb[idx].scale = 1.0f, P.lab_hb[idx].scaled_poly = orig_poly;
      continue;
    }
    if (idx < 0) {
      if (P.lab_hb_n >= 64) continue;
      idx = P.lab_hb_n++;
      P.lab_hb[idx].hit = h;
      P.lab_hb[idx].orig_poly = orig_poly;
      P.lab_hb[idx].scaled_poly = P.lab_hb_pool + (uint32_t)idx * 0x48u;
    }
    uint32_t dst = P.lab_hb[idx].scaled_poly;
    memcpy(VA(dst), VA(orig_poly), 0x48u);
    for (int k = 0; k < nv * 2; ++k) WF(dst + (uint32_t)k * 4u, MF(orig_poly + (uint32_t)k * 4u) * sc);
    WF(dst + 0x44u, orig_r * sc); /* broad-phase bounding radius */
    P.lab_hb[idx].orig_poly = orig_poly;
    P.lab_hb[idx].scale = sc;
    W32(h + 0x88u, dst);
  }
}

void car_update(car_state *c, const car_input *in) {
  if (!P.ready) return;
  P.traffic_read = 0;
#ifdef WMMT_EGL
  car_input test_in;
  if ((P.cmap_on || P.freeroam_unchained) && getenv("MT3DX_CMAP_STEER")) { /* test: MT3DX_CMAP_STEER=<steer>[,<from s>[,<for s>]]: a steady analog steer on a custom map, from that many s of driving, for that long */
    static int steps;
    float st = 0.0f, from = 0.0f, len = 1e9f;
    sscanf(getenv("MT3DX_CMAP_STEER"), "%f,%f,%f", &st, &from, &len);
    float t = (float)(steps++) / 60.0f;
    test_in = *in;
    test_in.analog = 1;
    test_in.steer = t >= from && t < from + len ? st : 0.0f;
    in = &test_in;
  }
#endif
  /* digital buttons: the arcade expects a wheel, so stand in for the driver's hands.
   * Turn in at a steady rate and centre faster, to full lock at any speed as the cabinet's
   * wheel goes; the tilt is a wheel already, followed closely */
  float target = in->steer;
  c->steer_in = target;
  {
    /* the buttons (keys, the D-pad): the push builds up at BUTTON STEERING SPEED (1..10: turn in at 0.6 x it, centre at 1.6 x it, in lock-widths a
     * second; 10 is straight to full lock as before), before the filter or the direct rate; an analog input goes through as it is */
    float *held = &P.steer_held;
    const int speed = in->touch && !in->analog ? touch_steer : btn_steer; /* (the touch keys: TOUCH CONTROLS' SENSITIVITY) */
    if (in->analog || speed >= 10) {
      *held = target;
    } else {
      float rate = fabsf(target) > fabsf(*held) && target * (*held) >= 0 ? 0.6f * (float)speed : 1.6f * (float)speed;
      float ds = target - *held;
      if (ds > rate / 60.0f) ds = rate / 60.0f;
      if (ds < -rate / 60.0f) ds = -rate / 60.0f;
      *held += ds;
    }
    target = *held;
    if (in->touch && !in->analog && touch_curve > 0) { /* TOUCH CONTROLS' CURVE: the push builds up slowly at first, then quicker (held^(1 + curve/5)) */
      const float e = 1.0f + 0.2f * (float)touch_curve, a = powf(fabsf(*held), e);
      target = *held < 0 ? -a : a;
    }
  }
  if (auto_center > 0 && !in->direct && !P.ai_on) { /* (not a CPU's car: it steers for itself) */
    /* STEERING AUTO-CENTER (the controls' layer, before the filter; the sim untouched): a real car's front wheels turn themselves into a slide (the caster's
     * aligning torque) when the driver lets go, and that catches it. While the steering is let go (fading out as it is pushed past a quarter), a
     * counter-steer by the body's slip angle, AUTO-CENTER / 3 of a lock per radian at 1 up to 3.5 at 10; none under 20 km/h or 1 degree of slip */
    const float hands = fabsf(target), w = hands >= 0.25f ? 0.0f : 1.0f - hands / 0.25f, slip = c->phys.slip_body;
    if (w > 0.0f && fabsf(c->phys.fwd) > 5.5f && fabsf(slip) > 0.017f) {
      float cs = slip * 0.35f * (float)auto_center;
      cs = cs < -1.0f ? -1.0f : cs > 1.0f ? 1.0f : cs;
      target += w * cs;
      target = target < -1.0f ? -1.0f : target > 1.0f ? 1.0f : target;
    }
  }
  if (filt_on && !in->direct) {
    /* filtered: first the counter-steer mapping (while the car slides, a push towards the way it is going is bent towards its cube); then a first-order
     *
     * lag, its time constant from SMOOTH */
    float slip = c->phys.slip_body, sa = fabsf(slip), x = target;
    if (filt_counter > 0 && x * slip > 0.0f) {
      float s = (sa - 0.07f) / 0.28f;
      s = s < 0.0f ? 0.0f : s > 1.0f ? 1.0f : s;
      float m = (float)filt_counter * 0.05f * s; /* (counter / 10 of the way, the counter in half steps) */
      x = x * (1.0f - m) + m * x * x * x;
    }
    float ta = (float)filt_smooth * 0.5f * 0.03f, y = c->steer;
    float ny = ta <= 1e-4f ? x : y + (x - y) * (1.0f - expf(-(1.0f / 60.0f) / ta));
    c->steer = ny;
  } else {
    float rate = in->analog ? 12.0f : fabsf(target) > fabsf(c->steer) && target * c->steer >= 0 ? 3.0f : 8.0f;
    float ds = target - c->steer;
    if (ds > rate / 60.0f) ds = rate / 60.0f;
    if (ds < -rate / 60.0f) ds = -rate / 60.0f;
    c->steer += ds;
  }

  /* clGameInput for CIO::Drive: wheel, pedals and the shift lever (gear - 1, -1 = neutral).
   * With AT the arcade ignores the lever. */
  if (P.manual) {
    if (in->gear > 0) P.lever = in->gear - 1 > P.top_lever ? P.top_lever : in->gear - 1;
    if (in->shift_up && P.lever < P.top_lever) P.lever++;
    if (in->shift_down && P.lever > -1) P.lever--;
  }
  if (P.ai_on) c->steer = in->steer;
  WF(P.gin, c->steer);
#ifdef WMMT_EGL
  if (!P.ai_on && (getenv("WMMT_PILOT") || AUTOP)) { /* test: the arcade's own pilot (CMcPilot) steers, flat out (and in a paused versus race) */
    uint32_t pilot = M32(RCA(98028dc));
    W32(pilot, M32(RCA(9802924)));
    W32(pilot + 4, M32(RCA(9802928)));
    call(f_89bcca8, 2, pilot, P.m);
    WF(P.gin, -MF(pilot + 0x14));
    if (getenv("WMMT_PILOT_LOG")) { /* test: what the pilot reads and answers, every 2 s */
      static int n;
      if (++n % 120 == 1)
        fprintf(stderr, "pilot: in %g %g, out +0x10 %g +0x14 %g +0x18 %g +0x1c %g\n", MF(pilot), MF(pilot + 4), MF(pilot + 0x10), MF(pilot + 0x14), MF(pilot + 0x18), MF(pilot + 0x1c));
    }
    if (getenv("WMMT_PILOT_BIAS")) WF(P.gin, MF(P.gin) + (float)atof(getenv("WMMT_PILOT_BIAS"))); /* test: a steady steering offset, to hug a lane */
  }
#endif
  if (AUTOP) { /* (held at the speed it had: the gas follows the shortfall and moves at a limited rate, so it never snaps on and off (the exhaust and turbo sounds) */
    const float want = fminf(1.0f, fmaxf(0.0f, (AUTOP_V - c->speed) * 0.3f));
    autop_gas += fminf(0.025f, fmaxf(-0.05f, want - autop_gas));
    WF(P.gin + 4, autop_gas), WF(P.gin + 8, AUTOP == 1 && c->speed > AUTOP_V + 2.0f ? 0.4f : 0.0f); /* (a paused versus: slowed to 120) */
  }
  else if (lab_test_on && car_sim_active() == 0 && (lab_test_gas || lab_test_steer != 0.0f)) {
    WF(P.gin, -lab_test_steer);
    WF(P.gin + 4, lab_test_gas ? 1.0f : 0.0f);
    WF(P.gin + 8, 0.0f);
  } else WF(P.gin + 4, in->throttle), WF(P.gin + 8, in->brake);
  W32(P.gin + 0x14, P.manual ? (uint32_t)P.lever : 0xffffffffu);
#ifndef FURA_LITE
  if (P.og.own.n) W32(P.gin + 0x14, (uint32_t)og_before(&P.og, P.m + M_ENGINE, P.manual, 0x302u >> (M32(STATE) & 31u) & 1u, P.lever, MF(P.m + M_SPEED)));
#endif
  /* Experimental Lab: capture rigid-body horizontal speed (P.m + 0xab0) before step.
   * Zero overhead when !LAB.active (single branch). */
  float lab_inv_m = 0.0f, lab_pre_spd_ms = 0.0f;
  float lab_gas = 0.0f, lab_brk = 0.0f, lab_str = 0.0f;
  float lab_safe_pos[3] = { 0, 0, 0 };
  if (LAB.active) {
    lab_safe_pos[0] = MF(P.m + 0xa98u);
    lab_safe_pos[1] = MF(P.m + 0xa9cu);
    lab_safe_pos[2] = MF(P.m + 0xaa0u);
    lab_gas = MF(P.gin + 4);
    lab_brk = MF(P.gin + 8);
    lab_str = -MF(P.gin);
    lab_inv_m = MF(P.m + 0x68u);
    if (lab_inv_m > 1e-9f) {
      float s_ms = lab_inv_m * 0.001f;
      float px = MF(P.m + 0xab0u) * s_ms, pz = MF(P.m + 0xab8u) * s_ms;
      lab_pre_spd_ms = sqrtf(px * px + pz * pz);
    }
    if (LAB.grip_mul != 1.0f || LAB.turn_mul != 1.0f) {
      float smul = (0.70f + 0.30f * LAB.grip_mul) * (LAB.turn_mul > 1.0f ? (1.0f + (LAB.turn_mul - 1.0f) * 0.35f) : LAB.turn_mul);
      float gst = MF(P.gin) * smul;
      if (gst > 1.0f) gst = 1.0f;
      if (gst < -1.0f) gst = -1.0f;
      WF(P.gin, gst);
    }
    /* Scale CEulerGeoAngle yaw inverse inertia (P.m + 0x7a4) for true full-lock turning sharpness */
    if (P.lab_orig_yaw_inv_i == 0.0f) {
      float yi = MF(P.m + 0x7a4u);
      if (yi > 1e-12f && isfinite(yi)) P.lab_orig_yaw_inv_i = yi;
    }
    if (P.lab_orig_yaw_inv_i > 0.0f) {
      WF(P.m + 0x7a4u, P.lab_orig_yaw_inv_i * LAB.turn_mul);
    }
  } else if (P.lab_orig_yaw_inv_i > 0.0f) {
    WF(P.m + 0x7a4u, P.lab_orig_yaw_inv_i);
  }
  lab_sync_hitboxes();
  /* Prevent CBranch route-pick deadlocks when any rival left or went silent at a junction */
  link_branch_guard();
  /* the arcade frame: the traffic's AI and life, the car, what everything hit, the
   * checkpoints and the time, the sounds' cues */
  call(f_8983f64, 1, P.gin_ptr);
#ifndef FURA_LITE
  if (P.og.own.n) og_after(&P.og, P.m + M_ENGINE, MF(P.m + M_SPEED));
#endif
  if (car_sim_active() == 0) ps_drive(); /* (the play style's loggers, after the frame: its contact records are this frame's; the player's car only) */
  /* Experimental Lab: smooth rigid-body linear momentum modifiers (P.m + 0xab0, inv_mass at +0x68).
   * P.m + 0xab0 * inv_mass is world velocity in mm/s (verified: 1000x c->speed in m/s).
   * Operating on linear momentum instead of display position avoids all collision/integrator jerking! */
  if (LAB.active && lab_inv_m > 1e-9f && M32(STATE) < 4 && c->race.countdown <= 0.0f) {
    const float *Mb = c->body;
    float s_ms = lab_inv_m * 0.001f; /* momentum -> m/s */
    float vx_ms = MF(P.m + 0xab0u) * s_ms;
    float vy_ms = MF(P.m + 0xab4u) * s_ms;
    float vz_ms = MF(P.m + 0xab8u) * s_ms;
    /* NaN / Inf safety guard: recover cleanly if an extreme collision ever produces NaN */
    if (!isfinite(vx_ms) || !isfinite(vy_ms) || !isfinite(vz_ms) ||
        !isfinite(MF(P.m + 0xa98u)) || !isfinite(MF(P.m + 0xaa0u))) {
      WF(P.m + 0xa98u, lab_safe_pos[0]); WF(P.m + 0xa9cu, lab_safe_pos[1]); WF(P.m + 0xaa0u, lab_safe_pos[2]);
      WF(P.m + 0x408u, lab_safe_pos[0]); WF(P.m + 0x40cu, lab_safe_pos[1]); WF(P.m + 0x410u, lab_safe_pos[2]);
      WF(P.m + 0xab0u, 0.0f); WF(P.m + 0xab4u, 0.0f); WF(P.m + 0xab8u, 0.0f);
      WF(P.m + 0xac8u, 0.0f); WF(P.m + 0xaccu, 0.0f); WF(P.m + 0xad0u, 0.0f);
      vx_ms = vy_ms = vz_ms = 0.0f;
    }
    float post_spd_h = sqrtf(vx_ms * vx_ms + vz_ms * vz_ms);
    int lab_changed = 0;

    /* 1. Wall / Traffic Speed Penalty override:
     * Guarded against airborne / turn-wall vaulting using height above road (P.m+0x40c - P.m+0x984).
     * Never lifts the car (vy clamped <= 0 on impact) and damps excessive sideways wall-push
     * so you glide cleanly along turn walls without ever launching or flying indefinitely. */
    float h_road_mm = MF(P.m + 0x40cu) - MF(P.m + 0x984u);
    if (LAB.speed_penalty > 0) {
      if (h_road_mm > 450.0f) {
        /* Airborne safety (grounded CoM ride height is ~240-280 mm): never boost in mid-air and pull back down */
        if (vy_ms > 0.0f) { vy_ms = 0.0f; lab_changed = 1; }
        if (h_road_mm > 550.0f && vy_ms > -6.0f) { vy_ms = -6.0f; lab_changed = 1; }
      } else if (lab_pre_spd_ms > 10.0f && lab_brk < 0.25f && post_spd_h > 2.0f) {
        float lost_ms = lab_pre_spd_ms - post_spd_h;
        if (lost_ms > 0.35f && lost_ms < 100.0f) {
          static const float RESTORE[4] = { 0.0f, 0.50f, 1.00f, 1.08f };
          float r = RESTORE[LAB.speed_penalty < 4 ? LAB.speed_penalty : 2];
          float target_h = post_spd_h + lost_ms * r;
          if (target_h > 155.0f) target_h = 155.0f;
          float sc = target_h / post_spd_h;
          vx_ms *= sc;
          vz_ms *= sc;
          /* Damp excessive sideways slide (>12 m/s) during wall contact into horizontal nose dir
           * so turn-wall hits glide smoothly instead of vaulting over the guardrail */
          float lat_c = vx_ms * Mb[0] + vz_ms * Mb[2];
          if (fabsf(lat_c) > 12.0f) {
            float excess = lat_c - (lat_c > 0.0f ? 12.0f : -12.0f);
            float fh_len = sqrtf(Mb[8] * Mb[8] + Mb[10] * Mb[10]);
            if (fh_len > 1e-4f) {
              vx_ms -= Mb[0] * excess * 0.5f;
              vz_ms -= Mb[2] * excess * 0.5f;
              /* Re-normalize horizontal speed to target_h */
              float nh = sqrtf(vx_ms * vx_ms + vz_ms * vz_ms);
              if (nh > 1.0f) { vx_ms *= target_h / nh; vz_ms *= target_h / nh; }
            }
          }
          if (vy_ms > 0.0f) vy_ms = 0.0f; /* zero upward lift on wall contact */
          /* Keep engine RPM up so transmission doesn't bog down after impact */
          float cur_rpm = MF(P.m + M_ENGINE + 8);
          float max_rpm = MF(M32(P.m + M_ENGINE) + 0x8c) * (6.2831853f / 60.0f);
          float new_rpm = cur_rpm + lost_ms * r * 8.0f;
          if (max_rpm > 100.0f && new_rpm > max_rpm * 0.96f) new_rpm = max_rpm * 0.96f;
          WF(P.m + M_ENGINE + 8, new_rpm);
          lab_changed = 1;
        }
      }
    }

    float fwd_ms = vx_ms * Mb[8] + vy_ms * Mb[9] + vz_ms * Mb[10];
    float lat_ms = vx_ms * Mb[0] + vy_ms * Mb[1] + vz_ms * Mb[2];
    float dv_fwd_ms = 0.0f, dv_lat_ms = 0.0f;

    /* 2. Power / Top Speed multiplier (directly accelerates or damps forward velocity) */
    if (LAB.power_mul != 1.0f && lab_gas > 0.1f) {
      float delta = LAB.power_mul - 1.0f;
      if (delta > 0.0f && fwd_ms < 155.0f) { /* cap ~558 km/h for spline stability */
        dv_fwd_ms += delta * lab_gas * (0.25f + fabsf(fwd_ms) * 0.0055f);
      } else if (delta < 0.0f && fwd_ms > 8.0f) {
        dv_fwd_ms += delta * fwd_ms * 0.015f;
      }
    }
    /* 3. Tire Grip / Drift lateral velocity modifier */
    if (LAB.grip_mul != 1.0f && fabsf(fwd_ms) > 8.0f) {
      if (LAB.grip_mul > 1.0f) {
        /* Super Grip / Rails: damp lateral slide cleanly & convert into forward drive */
        float damp = (LAB.grip_mul - 1.0f) * 0.35f;
        if (damp > 0.55f) damp = 0.55f;
        dv_lat_ms = -lat_ms * damp;
        dv_fwd_ms += fabsf(lat_ms) * damp * 0.15f;
      } else {
        /* Slippery / Ice: preserve & amplify lateral drift slide when turning,
         * with a soft velocity cap so prolonged slides stay controllable and fun. */
        float ice = 1.0f - LAB.grip_mul; /* 0.35 (slippery) .. 0.65 (ice) */
        dv_lat_ms = lat_ms * (ice * 0.035f) - lab_str * (ice * 0.28f) * fminf(fabsf(fwd_ms) / 35.0f, 1.5f);
        float max_lat = 18.0f + ice * 18.0f; /* ~24 m/s slippery, ~30 m/s ice */
        float next_lat = lat_ms + dv_lat_ms;
        if (next_lat > max_lat) dv_lat_ms = max_lat - lat_ms;
        if (next_lat < -max_lat) dv_lat_ms = -max_lat - lat_ms;
      }
    }
    /* 4. Turning sharpness crispness: snap yaw straight when steering released & tighten velocity bite */
    if (LAB.turn_mul > 1.0f && fabsf(fwd_ms) > 8.0f) {
      if (fabsf(lab_str) < 0.05f) {
        /* Damp residual yaw angular velocity (P.m + 0x7a8) for crisp straight-line recovery */
        WF(P.m + 0x7a8u, MF(P.m + 0x7a8u) * 0.82f);
      } else {
        /* Extra lateral bite proportional to turn sharpness so monster turns carve without understeer */
        float bite = fminf(0.35f, (LAB.turn_mul - 1.0f) * 0.22f * fmaxf(0.5f, LAB.grip_mul));
        dv_lat_ms -= lat_ms * bite;
        dv_fwd_ms += fabsf(lat_ms) * bite * 0.12f;
      }
    }
    if (dv_fwd_ms != 0.0f || dv_lat_ms != 0.0f) {
      vx_ms += Mb[8] * dv_fwd_ms + Mb[0] * dv_lat_ms;
      vy_ms += Mb[9] * dv_fwd_ms + Mb[1] * dv_lat_ms;
      vz_ms += Mb[10] * dv_fwd_ms + Mb[2] * dv_lat_ms;
      lab_changed = 1;
    }
    if (lab_changed && isfinite(vx_ms) && isfinite(vy_ms) && isfinite(vz_ms)) {
      float to_p = 1000.0f / lab_inv_m;
      WF(P.m + 0xab0u, vx_ms * to_p);
      WF(P.m + 0xab4u, vy_ms * to_p);
      WF(P.m + 0xab8u, vz_ms * to_p);
      /* Sync car-local momentum (P.m + 0xac8..0xad0) read by PreDrive on the next frame.
       * Verified via telemetry: ac8 = -lat_mm/s, ad0 = -fwd_mm/s. */
      float new_lat = vx_ms * Mb[0] + vy_ms * Mb[1] + vz_ms * Mb[2];
      float new_fwd = vx_ms * Mb[8] + vy_ms * Mb[9] + vz_ms * Mb[10];
      WF(P.m + 0xac8u, -new_lat * to_p);
      WF(P.m + 0xad0u, -new_fwd * to_p);
    }
  }
  /* GAME OPTIONS > TIME LIMIT off (or Open Free Roam / Custom Map): time left held at 999 */
  if (timer_off || P.freeroam_unchained || P.cmap_on) WF(RCA(9802a6c), 999.0f);
  /* the headlights' flash: the machine's +0x3b5 (clCarDisp's spot light and flares are on while it is 0; the packet's byte 0x41 is its inverse) is cleared inside the arcade
   * frame, so it is set after it, for the packet (lx_record) and the display (read_body) of this step */
  W8(P.m + 0x3b5u, in->flash ? 1u : 0u); /* (any race: read_body's display of this step shows it) */
  if (P.vs_race) net_set_flash(in->flash);
  if (P.big && P.vs_race) big_step();
  else if (P.vs_race) lx_record();

  float prev[3] = { c->pos[0], c->pos[1], c->pos[2] };
  float prev_speed = c->speed;
  read_body(c);
  if (P.cmap_on && P.cmap_native) {
    /* native: the machine is on the map already. The kill plane and water put it back where it last stood on land. */
    float dt_n = 1.0f / 60.0f;
    int grounded = cmapphys_on_ground(), surf = cmapphys_surface();
    if (grounded && surf != COL_SURF_WATER) {
      P.cmap_safe_t += dt_n;
      if (P.cmap_safe_t >= 1.2f) {
        P.cmap_safe_t = 0.0f;
        P.cmap_safe_pos[0] = c->pos[0], P.cmap_safe_pos[1] = c->pos[1], P.cmap_safe_pos[2] = c->pos[2];
        P.cmap_safe_yaw = c->yaw;
      }
    }
    c->on_ground = grounded;
    if (c->pos[1] < P.cmap_kill_y || (grounded && surf == COL_SURF_WATER)) {
      car_custom_map_reset();
      read_body(c);
      prev[0] = c->pos[0], prev[1] = c->pos[1], prev[2] = c->pos[2];
    }
    if (getenv("MT3DX_CMAP_LOG")) {
      static int nlf;
      int every = atoi(getenv("MT3DX_CMAP_LOG"));
      if (every < 1) every = 30;
      if (++nlf % every == 1 || every == 1)
        fprintf(stderr, "cmap_nat: pos=(%.1f,%.1f,%.1f) yaw=%.2f pr=%.0f/%.0f kmh=%.0f grd=%d surf=%d wall=%d wh=%.1f/%.1f/%.1f/%.1f\n", (double)c->pos[0], (double)c->pos[1], (double)c->pos[2],
                (double)c->yaw, (double)(asinf(fmaxf(-1.0f, fminf(1.0f, c->body[9]))) * 57.3f), (double)(asinf(fmaxf(-1.0f, fminf(1.0f, c->body[1]))) * 57.3f), (double)(c->speed * 3.6f), grounded, surf, (int)M8(P.m + 0xd4u), (double)cmapphys_wheel_h(0), (double)cmapphys_wheel_h(1),
                (double)cmapphys_wheel_h(2), (double)cmapphys_wheel_h(3));
    }
    read_camera(c);
  } else if (P.cmap_on && P.cmap_world && P.cmap_world->map) {
    /* Overlay original phys_rc.c CMachine velocity & yaw rate onto open-world WCL2 geometry! */
    const float dt = 1.0f / 60.0f;
    float orig_B[16];
    memcpy(orig_B, c->body, sizeof orig_B);
    /* Exact arcade ride height above road surface, low-pass filtered so hidden Wangan East
     * road ripples never jitter the open-world car height */
    float road_y_du = MF(P.m + 0x984u) * 0.01f;
    float raw_ride_h = orig_B[13] - road_y_du;
    if (!isfinite(raw_ride_h) || raw_ride_h < 0.0f || raw_ride_h > 8.0f) raw_ride_h = P.cmap_ride_h;
    P.cmap_ride_h += (raw_ride_h - P.cmap_ride_h) * 0.18f;
    float ride_h = P.cmap_ride_h;

    float inv_m = MF(P.m + 0x68u);
    float fwd_ms = 0.0f, lat_ms = 0.0f;
    if (inv_m > 1e-9f) {
      /* Read CMachine's TRUE rigid-body velocity directly from linear momentum (P.m+0xab0 * inv_m * 0.001 = m/s).
       * Unlike position differences, momentum NEVER spikes or teleports when P.m recenters on Wangan East! */
      float s_ms = inv_m * 0.001f;
      float vx_ms = MF(P.m + 0xab0u) * s_ms;
      float vy_ms = MF(P.m + 0xab4u) * s_ms;
      float vz_ms = MF(P.m + 0xab8u) * s_ms;
      if (isfinite(vx_ms) && isfinite(vy_ms) && isfinite(vz_ms)) {
        fwd_ms = vx_ms * orig_B[8] + vy_ms * orig_B[9] + vz_ms * orig_B[10];
        lat_ms = vx_ms * orig_B[0] + vy_ms * orig_B[1] + vz_ms * orig_B[2];
      }
    }
    /* Hard physical velocity bounds: mathematically impossible to ever teleport in 1 frame */
    if (!isfinite(fwd_ms)) fwd_ms = 0.0f;
    if (!isfinite(lat_ms)) lat_ms = 0.0f;
    fwd_ms = fmaxf(-10.0f, fminf(120.0f, fwd_ms));
    lat_ms = fmaxf(-50.0f, fminf(50.0f, lat_ms));

    float dyaw = P.cmap_last_dyaw;
    if (P.cmap_recentered) {
      /* Seamless 1-frame yaw hold across infinite-arena recenter */
      P.cmap_recentered = 0;
      P.cmap_prev_phy_yaw = c->yaw;
      P.cmap_prev_yaw_ok = 1;
    } else {
      dyaw = 0.0f;
      if (P.cmap_prev_yaw_ok) {
        dyaw = c->yaw - P.cmap_prev_phy_yaw;
        while (dyaw > 3.14159265f) dyaw -= 6.28318530f;
        while (dyaw < -3.14159265f) dyaw += 6.28318530f;
        if (fabsf(dyaw) > 0.12f) dyaw = P.cmap_last_dyaw;
      }
      P.cmap_prev_phy_yaw = c->yaw;
      P.cmap_prev_yaw_ok = 1;
      P.cmap_last_dyaw = dyaw;
    }
    P.cmap_last_fwd = fwd_ms;
    P.cmap_last_lat = lat_ms;
    /* Gradual reverse on brake pedal when stopped: smoothly accelerates 0 -> 15 km/h (4.17 m/s) */
    int reversing = 0;
    if (in->brake > 0.15f && in->throttle < 0.05f && fwd_ms <= 0.35f) {
      float target_rev = 4.167f * in->brake; /* 15 km/h max reverse */
      if (P.cmap_rev_ms < target_rev) {
        P.cmap_rev_ms += 3.6f * dt;
        if (P.cmap_rev_ms > target_rev) P.cmap_rev_ms = target_rev;
      } else {
        P.cmap_rev_ms -= 4.5f * dt;
        if (P.cmap_rev_ms < target_rev) P.cmap_rev_ms = target_rev;
      }
      fwd_ms = -P.cmap_rev_ms;
      reversing = (P.cmap_rev_ms > 0.05f);
    } else {
      if (in->throttle > 0.05f) P.cmap_rev_ms = 0.0f;
      else if (P.cmap_rev_ms > 0.0f) {
        P.cmap_rev_ms -= 5.5f * dt;
        if (P.cmap_rev_ms < 0.0f) P.cmap_rev_ms = 0.0f;
        if (fwd_ms <= 0.35f && P.cmap_rev_ms > 0.05f) {
          fwd_ms = -P.cmap_rev_ms;
          reversing = 1;
        }
      }
    }
    if (reversing) dyaw = in->steer * 1.15f * (P.cmap_rev_ms / 4.167f) * dt;
    P.cmap_yaw += dyaw;

    /* Infinite-Arena Recenter: keep CMachine safely centered on Wangan East's straight center lane
     * so it NEVER touches hidden Wangan walls or LimitReverse; invisible because velocity is read from momentum! */
    if (P.cmap_anchor_ok) {
      float sx_now = MF(P.m + 0x96cu);
      float odo_now = MF(P.m + 0x970u);
      float yaw_err = c->yaw - P.cmap_anchor_yaw;
      while (yaw_err > 3.14159265f) yaw_err -= 6.28318530f;
      while (yaw_err < -3.14159265f) yaw_err += 6.28318530f;
      if (fabsf(sx_now) > 2000.0f || fabsf(yaw_err) > 0.28f || fabsf(odo_now - P.cmap_anchor_odo) > 25000.0f) {
        /* Rotate world momentum (0xab0, 0xab8) by -yaw_err so local drift/fwd momentum stays 100% intact */
        float c_r = cosf(-yaw_err), s_r = sinf(-yaw_err);
        float px = MF(P.m + 0xab0u), pz = MF(P.m + 0xab8u);
        WF(P.m + 0xab0u,  px * c_r + pz * s_r);
        WF(P.m + 0xab8u, -px * s_r + pz * c_r);
        /* Restore Wangan straightaway anchor pose */
        WF(P.m + 0xa98u, P.cmap_anchor_pos[0]);
        WF(P.m + 0xa9cu, P.cmap_anchor_pos[1]);
        WF(P.m + 0xaa0u, P.cmap_anchor_pos[2]);
        WF(P.m + 0x408u, P.cmap_anchor_pos[0]);
        WF(P.m + 0x40cu, P.cmap_anchor_pos[1]);
        WF(P.m + 0x410u, P.cmap_anchor_pos[2]);
        for (int j = 0; j < 3; ++j) WF(P.m + 0x798u + 4u * (uint32_t)j, P.cmap_anchor_e[j]);
        for (int j = 0; j < 4; ++j) WF(P.m + 0x9f4u + 4u * (uint32_t)j, P.cmap_anchor_q[j]);
        for (int j = 0; j < 16; ++j) {
          WF(P.m + 0xa0cu + 4u * (uint32_t)j, P.cmap_anchor_m[j]);
          WF(P.m + 0xa4cu + 4u * (uint32_t)j, P.cmap_anchor_inv[j]);
        }
        W16(P.m + 0xa94u, P.cmap_anchor_phi);
        P.cmap_recentered = 1;
      }
    }
    if (getenv("MT3DX_CMAP_LOG")) {
      static int clf;
      if (++clf % 30 == 1)
        fprintf(stderr, "cmap_tel: st=%u fwd=%.1f lat=%.1f dyaw=%.4f sx=%.0f pos=(%.1f,%.1f,%.1f) grd=%d\n",
                (unsigned)M32(STATE), (double)fwd_ms, (double)lat_ms, (double)dyaw, (double)MF(P.m + 0x96cu),
                (double)P.cmap_pos[0], (double)P.cmap_pos[1], (double)P.cmap_pos[2], P.cmap_on_ground);
    }

    /* Unified 4-substep XZ motion + slope/ramp ground tracking + curb-clearing wall push:
     * Stepping ground & walls together in small (~1-2 du) increments guarantees the car climbs
     * steep embankments/ramps smoothly without EVER phasing through them or snagging on curbs! */
    float fx = sinf(P.cmap_yaw), fz = cosf(P.cmap_yaw);
    float rx = cosf(P.cmap_yaw), rz = -sinf(P.cmap_yaw);
    float step_dx = (fx * fwd_ms + rx * lat_ms) * 10.0f * dt;
    float step_dz = (fz * fwd_ms + rz * lat_ms) * 10.0f * dt;
    float sub_dt = dt * 0.25f;
    float wnx_sum = 0.0f, wnz_sum = 0.0f;
    int hit_wall = 0;
    float last_gn[3] = { 0.0f, 1.0f, 0.0f };
    int last_surf = COL_SURF_ASPHALT;
    int any_ground = 0;

    for (int sub = 0; sub < 4; ++sub) {
      float sub_prev_y = P.cmap_pos[1];
      P.cmap_pos[0] += step_dx * 0.25f;
      P.cmap_pos[2] += step_dz * 0.25f;
      P.cmap_vy -= 98.1f * sub_dt;
      if (P.cmap_vy < -450.0f) P.cmap_vy = -450.0f;
      P.cmap_pos[1] += P.cmap_vy * sub_dt;

      float gy = 0.0f, gn[3] = { 0.0f, 1.0f, 0.0f };
      int surf = COL_SURF_ASPHALT;
      /* Generous 2.6 m upward search climbs steep embankments & ramps while staying below 4.5 m overpasses */
      float y_hi = P.cmap_pos[1] + 26.0f, y_lo = P.cmap_pos[1] - 55.0f;
      int hit_g = col_ground_ex(P.cmap_world, P.cmap_pos[0], P.cmap_pos[2], y_hi, y_lo, &gy, gn, &surf);
      if (!hit_g) {
        /* 4-wheel footprint fallback: bridges tiny hairline seams between adjacent road tiles */
        static const float OFFS[4][2] = { { 7.0f, 0.0f }, { -7.0f, 0.0f }, { 0.0f, 7.0f }, { 0.0f, -7.0f } };
        for (int k = 0; k < 4 && !hit_g; ++k)
          hit_g = col_ground_ex(P.cmap_world, P.cmap_pos[0] + OFFS[k][0], P.cmap_pos[2] + OFFS[k][1], y_hi, y_lo, &gy, gn, &surf);
      }
      float snap_margin = P.cmap_on_ground ? 5.5f : 2.0f;
      if (hit_g && P.cmap_pos[1] <= gy) {
        /* Penetrating or climbing a slope/ramp: ALWAYS clamp onto surface (never phase through!) */
        float climb_vy = (gy - sub_prev_y) / sub_dt;
        P.cmap_pos[1] = gy;
        P.cmap_vy = 0.0f;
        P.cmap_on_ground = 1;
        any_ground = 1;
        last_gn[0] = gn[0]; last_gn[1] = gn[1]; last_gn[2] = gn[2];
        last_surf = surf;
        float clamped_climb = climb_vy > 0.0f ? fminf(climb_vy, 115.0f) : 0.0f;
        P.cmap_ramp_vy += (clamped_climb - P.cmap_ramp_vy) * 0.45f;
      } else if (hit_g && P.cmap_pos[1] <= gy + snap_margin) {
        /* Slightly above ground: launch if cresting a real jump ramp, else follow downhill cleanly */
        if (P.cmap_on_ground && P.cmap_ramp_vy > 36.0f && gy < sub_prev_y - 0.6f) {
          P.cmap_vy = P.cmap_ramp_vy * 0.85f;
          P.cmap_on_ground = 0;
          P.cmap_ramp_vy = 0.0f;
        } else if (P.cmap_vy <= 12.0f) {
          P.cmap_pos[1] = gy;
          P.cmap_vy = 0.0f;
          P.cmap_on_ground = 1;
          any_ground = 1;
          last_gn[0] = gn[0]; last_gn[1] = gn[1]; last_gn[2] = gn[2];
          last_surf = surf;
          P.cmap_ramp_vy *= 0.80f;
        } else {
          P.cmap_on_ground = 0;
        }
      } else {
        /* Left ground (ramp lip / cliff): carry upward ramp launch momentum into flight */
        if (P.cmap_on_ground && P.cmap_ramp_vy > 22.0f) P.cmap_vy = P.cmap_ramp_vy * 0.90f;
        P.cmap_on_ground = 0;
        P.cmap_ramp_vy = 0.0f;
      }

      /* Wall push AFTER ground climb, starting 5.5 du (55 cm) above tarmac so sidewalks/curbs/ramps never snag */
      float wnx = 0.0f, wnz = 0.0f;
      if (col_walls(P.cmap_world, &P.cmap_pos[0], &P.cmap_pos[2], P.cmap_pos[1] + 5.5f, P.cmap_pos[1] + 16.0f, 12.5f, &wnx, &wnz)) {
        wnx_sum += wnx; wnz_sum += wnz;
        hit_wall = 1;
      }
    }

    if (any_ground) {
      float nf = last_gn[0] * fx + last_gn[2] * fz;
      float nr = last_gn[0] * rx + last_gn[2] * rz;
      float tp = fmaxf(-0.55f, fminf(0.55f, atan2f(nf, last_gn[1])));
      float tr = fmaxf(-0.45f, fminf(0.45f, -atan2f(nr, last_gn[1])));
      P.cmap_pitch += (tp - P.cmap_pitch) * 0.14f;
      P.cmap_roll  += (tr - P.cmap_roll)  * 0.14f;
      if (last_surf != COL_SURF_WATER) {
        P.cmap_safe_t += dt;
        if (P.cmap_safe_t >= 1.2f) {
          P.cmap_safe_t = 0.0f;
          P.cmap_safe_pos[0] = P.cmap_pos[0]; P.cmap_safe_pos[1] = P.cmap_pos[1]; P.cmap_safe_pos[2] = P.cmap_pos[2];
          P.cmap_safe_yaw = P.cmap_yaw;
        }
      }
    } else {
      P.cmap_pitch *= 0.96f;
      P.cmap_roll  *= 0.95f;
    }

    /* Smooth visual vertical suspension filter: absorbs tiny polygon tile seams without lagging on hills */
    float dy_vis = P.cmap_pos[1] - P.cmap_vis_y;
    if (fabsf(dy_vis) > 6.0f || !P.cmap_on_ground) P.cmap_vis_y = P.cmap_pos[1];
    else P.cmap_vis_y += dy_vis * 0.42f;

    /* Wall impact momentum feedback & sparks */
    c->wall_hit = 0.0f;
    c->effect.spark = 0.0f;
    if (hit_wall) {
      float wl = sqrtf(wnx_sum * wnx_sum + wnz_sum * wnz_sum);
      if (wl > 1e-4f) {
        float wnx = wnx_sum / wl, wnz = wnz_sum / wl;
        float wvx = fx * fwd_ms + rx * lat_ms, wvz = fz * fwd_ms + rz * lat_ms;
        float vn = wvx * wnx + wvz * wnz;
        if (vn < 0.0f && inv_m > 1e-9f) {
          float imp = -vn;
          float damp = fmaxf(0.40f, 1.0f - imp * 0.015f);
          WF(P.m + 0xab0u, MF(P.m + 0xab0u) * damp);
          WF(P.m + 0xab8u, MF(P.m + 0xab8u) * damp);
          WF(P.m + 0xac8u, MF(P.m + 0xac8u) * damp);
          WF(P.m + 0xad0u, MF(P.m + 0xad0u) * damp);
          c->wall_hit = fminf(1.0f, imp / 16.0f);
          c->effect.spark = c->wall_hit;
          c->effect.at[0] = P.cmap_pos[0] - wnx * 9.0f;
          c->effect.at[1] = P.cmap_pos[1] + 6.0f;
          c->effect.at[2] = P.cmap_pos[2] - wnz * 9.0f;
          c->effect.dir[0] = wnx * 35.0f; c->effect.dir[1] = 16.0f; c->effect.dir[2] = wnz * 35.0f;
        }
      }
    }
    if (P.cmap_pos[1] < P.cmap_kill_y || (P.cmap_on_ground && last_surf == COL_SURF_WATER))
      car_custom_map_reset();

    /* Build flush open-world body matrix using phys_rc.c's exact ride height & suspension lean! */
    float cy = cosf(P.cmap_yaw), sy = sinf(P.cmap_yaw);
    float cp = cosf(P.cmap_pitch), sp = sinf(P.cmap_pitch);
    float tot_roll = P.cmap_roll + c->roll;
    float cr = cosf(tot_roll), sr = sinf(tot_roll);
    float *B = c->body;
    B[0] = cy * cr + sy * sp * sr;  B[1] = cp * sr;  B[2]  = -sy * cr + cy * sp * sr; B[3]  = 0.0f;
    B[4] = -cy * sr + sy * sp * cr; B[5] = cp * cr;  B[6]  = sy * sr + cy * sp * cr;  B[7]  = 0.0f;
    B[8] = sy * cp;                 B[9] = -sp;      B[10] = cy * cp;                 B[11] = 0.0f;
    B[12] = P.cmap_pos[0]; B[13] = P.cmap_vis_y + ride_h; B[14] = P.cmap_pos[2];     B[15] = 1.0f;
    c->pos[0] = B[12]; c->pos[1] = B[13]; c->pos[2] = B[14];
    c->yaw = P.cmap_yaw; c->pitch = P.cmap_pitch; c->roll = tot_roll;
    c->on_ground = P.cmap_on_ground;
    effect_to_map(&c->effect, orig_B, B); /* (the tyre marks and smoke where the car is shown, not on the hidden course) */

    /* Silky-smooth arcade chase camera (damped yaw & elevation eliminates polygon-seam jitter!),
     * then apply all 8 camera modes + distance + Cinematic Cam */
    if (!P.cmap_cam_init) {
      P.cmap_cam_yaw = P.cmap_yaw;
      P.cmap_cam_y = B[13];
      P.cmap_cam_at_y = B[13];
      P.cmap_cam_init = 1;
    } else {
      float yd = P.cmap_yaw - P.cmap_cam_yaw;
      while (yd > 3.14159265f) yd -= 6.28318530f;
      while (yd < -3.14159265f) yd += 6.28318530f;
      P.cmap_cam_yaw += yd * 0.18f;
      P.cmap_cam_y += (B[13] - P.cmap_cam_y) * 0.22f;
      P.cmap_cam_at_y += (B[13] - P.cmap_cam_at_y) * 0.28f;
    }
    float cfx = sinf(P.cmap_cam_yaw), cfz = cosf(P.cmap_cam_yaw);
    float eye[3] = { B[12] - cfx * 56.0f, P.cmap_cam_y + 16.5f, B[14] - cfz * 56.0f };
    float at[3]  = { B[12] + fx * 30.0f,  P.cmap_cam_at_y + 9.0f, B[14] + fz * 30.0f };
    const float wup[3] = { 0.0f, 1.0f, 0.0f };
    cam_build_lookat(c->cam_view, c->cam_pos, eye, at, wup);
    c->cam_fov = 1.16f;
    c->cam_near = 1.5f;
    car_apply_freeroam_camera(c);
  } else {
    read_camera(c);
  }
  if (unseen) c->n_traffic = c->n_tse = c->n_oncomer = 0, memset(c->rival_shown, 0, sizeof c->rival_shown);
  else read_others(c);
  rival_impacts(c);
  read_race(&c->race);
  if (P.freeroam_unchained || P.cmap_on) c->race.jct_state = 0, c->race.sign = 0; /* (Open Roam: no route, so no route signs: they point the wrong way once the car turns round) */
  if (P.cmap_on) {
    c->race.extended = 0.0f;
    c->race.lines = 0;
  }
  if (P.cmap_on) { /* a custom map's minimap looks at the car itself; its heading as the arcade's: the yaw turned half round */
    c->race.map_x = c->pos[0], c->race.map_z = c->pos[2], c->race.map_angle = c->yaw + 3.14159265f;
  }
  rival_map(c);
  read_se(&c->se);
  if (P.cmap_on && !P.cmap_native) {
    c->camfx[0] = c->camfx[1] = c->camfx[2] = c->camfx[3] = 0.0f;
  } else {
    c->camfx[0] = MF(P.m + 0xb60 + 8), c->camfx[1] = MF(P.m + 0xb60 + 0xc);
    c->camfx[2] = MF(P.m + 0xb60 + 0x14), c->camfx[3] = MF(P.m + 0xb60 + 0x18);
  }
  if (P.cmap_warped) P.cmap_warped = 0, memcpy(prev, c->pos, sizeof prev);
  /* velocity from the frame's displacement (display units per frame -> m/s) */
  float v[3] = { (c->pos[0] - prev[0]) * 6.0f, (c->pos[1] - prev[1]) * 6.0f, (c->pos[2] - prev[2]) * 6.0f };
  const float *M = c->body;
  c->speed = v[0] * M[8] + v[1] * M[9] + v[2] * M[10];
  autop_speed = c->speed;
  float lateral = v[0] * M[0] + v[1] * M[1] + v[2] * M[2];
  if (P.freeroam_unchained && !P.cmap_on && getenv("MT3DX_CMAP_LOG")) { /* test: Open Roam on a stock city, every n frames */
    static int nrl;
    int every = atoi(getenv("MT3DX_CMAP_LOG"));
    if (every < 1) every = 30;
    if (++nrl % every == 1 || every == 1)
      fprintf(stderr, "roam: pos=(%.1f,%.1f,%.1f) yaw=%.2f kmh=%.0f area=%d next=%d remain=%.0f wall=%d traffic=%d oncomer=%d\n", (double)c->pos[0], (double)c->pos[1],
              (double)c->pos[2], (double)c->yaw, (double)(c->speed * 3.6f), c->race.area, c->race.next_area, (double)c->race.remain, (int)M8(P.m + 0xd4u), c->n_traffic,
              c->n_oncomer);
  }
  if (lab_test_on && car_sim_active() == 0) {
    static int lt_f;
    if (++lt_f % 30 == 0) {
      float im = MF(P.m + 0x68u);
      float vx = MF(P.m + 0xab0u) * im, vy = MF(P.m + 0xab4u) * im, vz = MF(P.m + 0xab8u) * im;
      float fv = vx * M[8] + vy * M[9] + vz * M[10];
      float lv = vx * M[0] + vy * M[1] + vz * M[2];
      float dx = c->cam_pos[0] - c->pos[0], dy = c->cam_pos[1] - c->pos[1], dz = c->cam_pos[2] - c->pos[2];
      float cd = sqrtf(dx * dx + dy * dy + dz * dz);
      float hr = MF(P.m + 0x40cu) - MF(P.m + 0x984u);
      uint32_t hp = M32(P.m + 0x90u + 0x88u);
      float hbr = hp ? MF(hp + 0x44u) : 0.0f;
      fprintf(stderr, "lab_tel: f=%d kmh=%.1f yaw=%.1f vy=%.2f hr=%.0f hb_r=%.0f cam_d=%.2f traf=%d\n",
              lt_f, c->speed * 3.6f, c->yaw * 57.2958f, vy * 0.001f, hr, hbr, cd, c->n_traffic);
    }
  }

  c->rpm = MF(P.m + M_ENGINE + 8) * (60.0f / 6.2831853f);
  /* CEngine::GetRevRate: rpm over the engine's rev limit (its parameters' +0x8c) */
  float limit = MF(M32(P.m + M_ENGINE) + 0x8c);
  c->rev_rate = limit > 0 ? fminf(1.0f, fmaxf(0.0f, c->rpm / limit)) : 0;
  c->boost = MF(P.m + M_TURBO + 4);
  {
    static float pvel[3];
    read_phys(c, v, pvel, phys_have);
    memcpy(pvel, v, sizeof pvel);
    phys_have = 1;
  }
  int gear = gear_in();
  /* a manual car while a countdown runs (the 10-in-a-row's restart after a beaten rival: the engine's gear is the rolling start's 2nd while the
   * driver's lever, the port's own, is still where it was, 5th): the lever's gear is the one that is in once the race runs, so it is the one shown
   * (the display dropped to 2 and jumped back at the start, issue 11) */
  if (P.manual && c->race.countdown > 0.0f && P.lever >= 0 && P.lever != gear - 1) gear = P.lever + 1;
  { /* A cutscene that goes on at the car's speed puts the car back at its first point (CMachine::SetFirstPos), and CTransmission::SetFirst picks the rolling start's gear
     * for it, 2nd, at whatever speed the car has: the engine over-revs in a "money shift" and the gear shown drops from 4th to 2nd (issue 41). A fall of two gears or more in
     * one step at a speed that is kept, not a shift the driver asked for (the manual's lever below the new gear, no gear key pressed; the automatic does not skip gears
     * by itself), is that: the gear it was in is put back. */
    const int prev_gear = c->gear;
    if (prev_gear >= 3 && c->race.play_state == 2 && c->race.countdown <= 0.0f && !GK.active && prev_gear - gear >= 2 && fabsf(prev_speed) > 10.0f && fabsf(c->speed) > 0.9f * fabsf(prev_speed) &&
        (!P.manual || (!in->gear && !in->shift_down && gear - 1 != P.lever))) {
      fprintf(stderr, "gear: fell from %d to %d in one step at %.0f km/h with no shift asked for (a cutscene's restart): put back\n", prev_gear, gear, (double)fabsf(c->speed) * 3.6);
      gear_put(prev_gear);
      gear = prev_gear;
      if (P.manual) P.lever = prev_gear - 1 > P.top_lever ? P.top_lever : prev_gear - 1;
    }
  }
  { /* the gear kept through a restart (see GK) */
    const int running = c->race.play_state == 2 && c->race.countdown <= 0.0f;
    if (CARRY && CARRY_LIVE) { /* the story's second race: the gear the first one ended in, from the first step, whether or not a countdown runs */
      if (gear != CARRY) {
        fprintf(stderr, "gear: a story select's next race starts in %d, the first one ended in %d (the countdown %.1f, play state %d): keeping %d\n", gear, CARRY, (double)c->race.countdown, c->race.play_state, CARRY);
        gear_put(CARRY), gear = CARRY;
        if (P.manual) P.lever = CARRY - 1 > P.top_lever ? P.top_lever : CARRY - 1;
      }
    }
    if (running) GK.running = 1, GK.keep = gear, GK.active = 0, GK.forced = 0, GK.spd = fabsf(c->speed), CARRY = CARRY_LIVE ? 0 : CARRY;
    else if (GK.running && c->race.countdown > 0.0f && c->race.play_state <= 2 && GK.keep >= 1) {
      GK.running = 0, GK.active = 1, GK.forced = 0;
      fprintf(stderr, "gear: the race went back to a countdown in gear %d (the engine's now %d, the lever %d): keeping %d\n", GK.keep, gear, P.lever + 1, GK.keep);
    }
    /* A cutscene's restart goes on at the car's speed, so the gear it was in is still the right one; the 10-in-a-row's restart after a beaten rival is a rolling start at a
     * speed of its own, where the arcade's 2nd is the right gear and a kept 5th is money-shifted down at the lights (a car that slows a great deal). A car that is well
     * under the speed it had is that one: the arcade's gear goes back in. */
    if (GK.active && c->race.countdown > 0.0f && GK.spd > 15.0f && fabsf(c->speed) < 0.6f * GK.spd) {
      fprintf(stderr, "gear: not kept: the restart's speed %.0f km/h is well under the %.0f it had (a rolling start): the arcade's %d stays\n", (double)fabsf(c->speed) * 3.6, (double)GK.spd * 3.6, GK.forced ? GK.orig : gear);
      if (GK.forced && GK.orig >= 1) gear_put(GK.orig), gear = GK.orig;
      GK.active = 0, GK.keep = 0;
    }
    if (GK.active) {
      if (c->race.countdown > 0.0f) {
        if (!GK.forced) GK.orig = gear_in(), GK.forced = 1;
        if (gear != GK.keep) gear_put(GK.keep), gear = GK.keep;
        if (P.manual) P.lever = GK.keep - 1 > P.top_lever ? P.top_lever : GK.keep - 1;
      } else {
        GK.active = 0;
      }
    }
  }
  if (gear != c->gear && c->gear) {
    c->shift_event = gear > c->gear ? 1 : -1;
    if (getenv("MT3DX_LOG")) fprintf(stderr, "gear: %d -> %d at %.0f km/h (lever %d, play state %d)\n", c->gear, gear, (double)fabsf(c->speed) * 3.6, P.lever + 1, c->race.play_state);
  }
  c->gear = gear;

  /* effect cues: squeal from sideways speed, impact from a sudden loss of speed */
  float squeal = fminf(1.0f, fmaxf(0.0f, (fabsf(lateral) - 1.5f) / 5.0f));
  if (in->brake > 0.5f && fabsf(c->speed) > 15.0f) squeal = fmaxf(squeal, 0.7f * in->brake);
  c->slip += (squeal - c->slip) * 0.15f;
  float lost = fabsf(prev_speed) - fabsf(c->speed);
  c->wall_hit = fmaxf(0.0f, c->wall_hit - 1.0f / 60.0f);
  if (hits) {
    /* the frame's change of velocity across the ground, past what the tyres do (about 1.5 g,
     * 0.25 m/s a frame; a hard corner flat out comes to 0.4 on the Mi 6's log). Sliding along
     * a wall at 120 km/h bounces 0.5..0.7 m/s a frame: the wall's loop; a crash (snd_update's
     * from impact 6) from 0.8 m/s, a car's or a wall's hit */
    float dx = v[0] - c->vel[0], dz = v[2] - c->vel[2], dv = sqrtf(dx * dx + dz * dz);
    if (c->vel_ok && dv > 0.5f) c->wall_hit = 0.3f;
    if (c->vel_ok && dv > 0.8f) c->impact = fmaxf(c->impact, dv * 12.0f);
    /* the arcade's scrape: the wall's loop while it lasts, a light crash as it starts after
     * half a second clear (it flickers on and off along a wall) */
    if (c->effect.spark > 0.0f) {
      c->wall_hit = fmaxf(c->wall_hit, 0.2f);
      if (!c->sparked) c->impact = fmaxf(c->impact, 7.0f);
    }
    c->sparked = c->effect.spark > 0.0f ? SPARK_CLEAR : c->sparked > 0 ? c->sparked - 1 : 0;
    memcpy(c->vel, v, sizeof c->vel);
    c->vel_ok = 1;
  } else if (lost > 0.4f) { /* beyond what the brakes do (about 1.5 g = 0.25 m/s per frame) */
    c->impact = fmaxf(c->impact, lost * 4.0f);
    c->wall_hit = 0.3f;
  }
}

/* ---- Multi-instance physics context switching for 2P-4P local split-screen ---- */
typedef struct {
  int inited;
  rc_ctx_t rc;
  typeof(P) p;
  typeof(SK) sk;
  typeof(RH) rh;
  typeof(ONC_LAMP) onc;
  int autop;
  float autop_v;
  unsigned link_gone;
  uint32_t gone_cnt[CAR_LINK_MACHINES];
  uint32_t branch_prev_state;
  int branch_wait_frames;
  unsigned branch_warned_mask;
  uint32_t peer_last_cnt[CAR_LINK_MACHINES];
  int peer_stall_frames[CAR_LINK_MACHINES];
  int peer_cnt_seen[CAR_LINK_MACHINES];
  int phys_have;
  int16_t an_prev[CAR_LINK_MACHINES][3];
  uint32_t an_prev_cnt[CAR_LINK_MACHINES];
  float an_rate[CAR_LINK_MACHINES][3];
  int an_ok[CAR_LINK_MACHINES];
  float sp_pos[CAR_LINK_MACHINES][3], sp_vel[CAR_LINK_MACHINES][3];
  uint32_t sp_cnt[CAR_LINK_MACHINES];
  int sp_ok[CAR_LINK_MACHINES];
} car_sim_slot_t;

static car_sim_slot_t SIM_SLOTS[CAR_VERSUS_MAX];
static int SIM_CUR = 0;

static void car_sim_save_cur(void) {
  car_sim_slot_t *s = &SIM_SLOTS[SIM_CUR];
  s->inited = 1;
  rc_ctx_save(&s->rc);
  s->p = P;
  s->sk = SK;
  memcpy(s->rh, RH, sizeof RH);
  memcpy(s->onc, ONC_LAMP, sizeof ONC_LAMP);
  s->autop = AUTOP;
  s->autop_v = AUTOP_V;
  s->link_gone = link_gone;
  memcpy(s->gone_cnt, gone_cnt, sizeof gone_cnt);
  s->branch_prev_state = branch_prev_state;
  s->branch_wait_frames = branch_wait_frames;
  s->branch_warned_mask = branch_warned_mask;
  memcpy(s->peer_last_cnt, peer_last_cnt, sizeof peer_last_cnt);
  memcpy(s->peer_stall_frames, peer_stall_frames, sizeof peer_stall_frames);
  memcpy(s->peer_cnt_seen, peer_cnt_seen, sizeof peer_cnt_seen);
  s->phys_have = phys_have;
  memcpy(s->an_prev, an_prev, sizeof an_prev);
  memcpy(s->an_prev_cnt, an_prev_cnt, sizeof an_prev_cnt);
  memcpy(s->an_rate, an_rate, sizeof an_rate);
  memcpy(s->an_ok, an_ok, sizeof an_ok);
  memcpy(s->sp_pos, sp_pos, sizeof sp_pos);
  memcpy(s->sp_vel, sp_vel, sizeof sp_vel);
  memcpy(s->sp_cnt, sp_cnt, sizeof sp_cnt);
  memcpy(s->sp_ok, sp_ok, sizeof sp_ok);
}

void car_sim_select(int slot) {
  if (slot < 0 || slot >= CAR_VERSUS_MAX || slot == SIM_CUR) return;
  char img[1024], cfg[1024];
  memcpy(img, P.image, sizeof img);
  memcpy(cfg, P.config, sizeof cfg);
  car_sim_save_cur();
  SIM_CUR = slot;
  car_sim_slot_t *s = &SIM_SLOTS[slot];
  if (!s->inited) {
    memset(s, 0, sizeof *s);
    s->inited = 1;
    s->p.view = CAR_VIEW_BEHIND;
    memcpy(s->p.image, img, sizeof img);
    memcpy(s->p.config, cfg, sizeof cfg);
  }
  rc_ctx_load(&s->rc);
  P = s->p;
  if (!P.image[0]) memcpy(P.image, img, sizeof img);
  if (!P.config[0]) memcpy(P.config, cfg, sizeof cfg);
  SK = s->sk;
  memcpy(RH, s->rh, sizeof RH);
  memcpy(ONC_LAMP, s->onc, sizeof ONC_LAMP);
  AUTOP = s->autop;
  AUTOP_V = s->autop_v;
  link_gone = s->link_gone;
  memcpy(gone_cnt, s->gone_cnt, sizeof gone_cnt);
  branch_prev_state = s->branch_prev_state;
  branch_wait_frames = s->branch_wait_frames;
  branch_warned_mask = s->branch_warned_mask;
  memcpy(peer_last_cnt, s->peer_last_cnt, sizeof peer_last_cnt);
  memcpy(peer_stall_frames, s->peer_stall_frames, sizeof peer_stall_frames);
  memcpy(peer_cnt_seen, s->peer_cnt_seen, sizeof peer_cnt_seen);
  phys_have = s->phys_have;
  memcpy(an_prev, s->an_prev, sizeof an_prev);
  memcpy(an_prev_cnt, s->an_prev_cnt, sizeof an_prev_cnt);
  memcpy(an_rate, s->an_rate, sizeof an_rate);
  memcpy(an_ok, s->an_ok, sizeof an_ok);
  memcpy(sp_pos, s->sp_pos, sizeof sp_pos);
  memcpy(sp_vel, s->sp_vel, sizeof sp_vel);
  memcpy(sp_cnt, s->sp_cnt, sizeof sp_cnt);
  memcpy(sp_ok, s->sp_ok, sizeof sp_ok);
  rc_config_dir = P.config;
}

int car_sim_active(void) { return SIM_CUR; }
static int car_multi_sim(void) { return SIM_SLOTS[1].inited != 0; }

void car_sim_free_extras(void) {
  car_sim_select(0);
  for (int i = 1; i < CAR_VERSUS_MAX; ++i) {
    rc_ctx_free(&SIM_SLOTS[i].rc);
    memset(&SIM_SLOTS[i], 0, sizeof SIM_SLOTS[i]);
  }
}

/* A versus of more than 4 in this program: a traffic car somebody hit has moved a little differently in each copy. After a step of them all, the one in the
 * copy of the car nearest to it holds for all (the copies' addresses are the same; OWN: what is about the copy's own car). */
void car_traffic_share(void) {
#if defined(RCF_BIG) && RCF_BIG && !defined(FURA_LITE)
  if (!P.big) return;
  enum { ONE = 0x618, AI = 0xc, OWN = 0x4b8, OWN_END = 0x4e0 };
  uint8_t *mem[CAR_VERSUS_MAX];
  float odo[CAR_VERSUS_MAX], side[CAR_VERSUS_MAX];
  const int n = P.vs_n + 1, cur = SIM_CUR;
  const uint32_t gen = M32(OTHER_GEN_PTR);
  uint8_t *const keep = rc_mem;
#define IN(q, a) (mem[q] + ((a) - RC_MEM_BASE))
  for (int q = 0; q < n; ++q) {
    mem[q] = q == cur ? keep : SIM_SLOTS[q].rc.mem;
    if (!mem[q]) return;
    rc_mem = mem[q];
    const uint32_t m = M32(MACHINE_PTR);
    side[q] = MF(m + 0x96cu), odo[q] = MF(m + 0x970u);
    rc_mem = keep;
  }
  for (uint32_t i = 0; i < CAR_TRAFFIC; ++i) {
    const uint32_t alive = gen + 0x4a6cu + i, c = gen + 0xbcu + ONE * i, ai = gen + 0x49dcu + AI * i;
    if (!M8(alive)) continue;
    int best = 0;
    float d = INFINITY;
    for (int q = 0; q < n; ++q) {
      const float dx = MF(c + 0x3bcu) - side[q], dy = MF(c + 0x3c0u) - odo[q], dd = dx * dx + dy * dy;
      if (dd < d) d = dd, best = q;
    }
    for (int q = 0; q < n; ++q) {
      if (q == best || !*IN(q, alive) || !*IN(best, alive) || memcmp(IN(q, c + 4u), IN(best, c + 4u), 4)) continue; /* (not the same car: +4 its number) */
      memcpy(IN(q, c), IN(best, c), OWN);
      memcpy(IN(q, c + OWN_END), IN(best, c + OWN_END), ONE - OWN_END);
      memcpy(IN(q, ai), IN(best, ai), AI);
    }
  }
#undef IN
#endif
}

void car_set_ai_pilot(int on) { P.ai_on = on != 0; }

#if defined(RCF_ALL) && RCF_ALL
static void fn_phi_ahead(void) { rc_dispatch(RCF_SLIT_PHIAHEAD_ADDR); }
static void fn_sect_info(void) { rc_dispatch(RCF_SLIT_SECTINFO_ADDR); }
static uint16_t road_phi_ahead(float ahead_mm) { /* CSlitAdv::GetApproxPhi_Sporadically(ahead, span) */
  uint32_t out = RC_STACK_TOP - 0x120u;
  W32(out, 0);
  call(fn_phi_ahead, 4, out, P.m + 0x7b4u, fbits(ahead_mm), fbits(5000.0f));
  return M16(out);
}

/* The walls and the bends ahead, from the course's own sections (SSectionData, 0x28 bytes, about 10 m apart: +0 odometer, +4 x, +8 z, +0xc and
 * +0x10 the direction to the right, +0x14 the left wall, +0x18 the right one). GetSectInfo_InterArea goes on into the next area once the route is
 * decided; before that it stays at the end of this one. The lateral zero moves under 0.6 m from an area to the next, so sx holds across a junction. */
typedef struct { float odo, x, z, rx, rz; } road_place;

static void add_island(car_road_info *out, int i, int n, float lo, float hi) {
  out->isl_lo[n][i] = fminf(out->isl_lo[n][i], lo);
  out->isl_hi[n][i] = fmaxf(out->isl_hi[n][i], hi);
}

/* What stands in the road between the walls, not in the walls' lists: the bridge piers and the toll gates. An SAreaData's list at +0xb0 is of (polygon,
 * first and last odometer), up to a null polygon; its corners (x, z), 8 at the most, and their number at +0x40. (The tables at +0x48 and +0x50 are the
 * painted zebra: a car drives over it.) */
typedef struct { uint32_t poly; int last; } island_slot; /* whose number this is, and the last sample it is in */
static void read_islands(car_road_info *out, int i, uint32_t area, const road_place *at, island_slot *slot) {
  const float half = 0.5f * CAR_ROAD_STEP;
  for (int n = 0; n < CAR_ROAD_ISLANDS; ++n) out->isl_lo[n][i] = 1e9f, out->isl_hi[n][i] = -1e9f;
  for (uint32_t r = M32(area + 0xb0u); r && M32(r); r += 0x10u) {
    if (MF(r + 4u) > at->odo + half || MF(r + 8u) < at->odo - half) continue;
    const uint32_t poly = M32(r), corners = M32(poly + 0x40u);
    /* each keeps its number: the drivers look at 60 m of one number at a time, and two gate posts under the same one would close the gate between them */
    int n = 0, in = 0;
    while (n < CAR_ROAD_ISLANDS && slot[n].poly != poly) ++n;
    if (n == CAR_ROAD_ISLANDS)
      for (n = 0; n < CAR_ROAD_ISLANDS && slot[n].poly && slot[n].last > i - 7;) ++n;
    if (n == CAR_ROAD_ISLANDS) continue;
    float d0 = 0.0f, x0 = 0.0f;
    for (uint32_t c = 0; corners && corners <= 8u && c <= corners; ++c) { /* (each edge, cut to this sample's 10 m) */
      const uint32_t v = poly + 8u * (c % corners);
      const float px = MF(v) - at->x, pz = MF(v + 4u) - at->z;
      const float d1 = pz * at->rx - px * at->rz, x1 = px * at->rx + pz * at->rz; /* (forward, right) */
      if (c > 0 && fminf(d0, d1) <= half && fmaxf(d0, d1) >= -half) {
        const float w = fabsf(d1 - d0) > 1.0f ? (x1 - x0) / (d1 - d0) : 0.0f;
        const float a = x0 + (fmaxf(-half, fminf(half, d0)) - d0) * w, b = x1 + (fmaxf(-half, fminf(half, d1)) - d1) * w;
        add_island(out, i, n, fminf(a, b), fmaxf(a, b));
        in = 1;
      }
      d0 = d1, x0 = x1;
    }
    if (in) slot[n] = (island_slot){ poly, i };
  }
}

static uint32_t road_sect(float odo, road_place *at, float *lo, float *hi) { /* the course at an odometer; the area it is in */
  const uint32_t slit = P.m + 0x7b4u, info = RC_STACK_TOP - 0x140u; /* SSectInfo: the area, the section, the way to the next one */
  call(fn_sect_info, 3, info, slit, fbits(odo));
  const uint32_t s = M32(M32(info) + 0x24u) + 0x28u * M32(info + 4u);
  const float t = MF(info + 8u), u = 1.0f - t;
  at->odo = u * MF(s) + t * MF(s + 0x28u);
  at->x = u * MF(s + 4u) + t * MF(s + 0x2cu), at->z = u * MF(s + 8u) + t * MF(s + 0x30u);
  at->rx = u * MF(s + 0xcu) + t * MF(s + 0x34u), at->rz = u * MF(s + 0x10u) + t * MF(s + 0x38u);
  const uint32_t near = t < 0.5f ? s : s + 0x28u; /* (a wall juts out at a section, not between two: that one's own too, or a car sees it from some places only) */
  *lo = fmaxf(u * MF(s + 0x14u) + t * MF(s + 0x3cu), MF(near + 0x14u));
  *hi = fminf(u * MF(s + 0x18u) + t * MF(s + 0x40u), MF(near + 0x18u));
  return M32(info);
}
static void read_road_ahead(car_road_info *out, float from) { /* from: past the car (its phi is asked for from there) */
  road_place at;
  island_slot slot[CAR_ROAD_ISLANDS] = {{ 0 }};
  uint16_t phi = road_phi_ahead(from);
  uint32_t was = 0;
  float was_odo = 0.0f;
  for (int i = 0; i < CAR_ROAD_AHEAD; ++i) {
    const uint32_t area = road_sect(out->odo + (float)i * CAR_ROAD_STEP, &at, &out->lo[i], &out->hi[i]);
    out->k[i] = 0.0f;
    read_islands(out, i, area, &at, slot);
    if (i > 0) { /* (the sections' own directions to the right are up to 4 degrees off what the car meets) */
      uint16_t on = road_phi_ahead(from + (float)i * CAR_ROAD_STEP);
      if (!on && area == was && at.odo - was_odo < 0.99f * CAR_ROAD_STEP) on = phi; /* (past the area's end, a split not decided yet: no direction, not a hairpin) */
      out->k[i - 1] = phi_diff_rad(phi, on) / (CAR_ROAD_STEP * 0.001f);
      phi = on;
    }
    was = area, was_odo = at.odo;
  }
}
#else /* (no names in phys_rc.c: a straight road, today's walls) */
static uint16_t road_phi_ahead(float ahead_mm) { (void)ahead_mm; return 0; }
static void read_road_ahead(car_road_info *out, float from) {
  (void)from;
  for (int i = 0; i < CAR_ROAD_AHEAD; ++i) out->lo[i] = out->sx_min, out->hi[i] = out->sx_max;
}
#endif

static float phi_diff_rad(uint16_t a, uint16_t b) {
  int16_t d = (int16_t)(b - a);
  return (float)d * (3.14159265f / 32768.0f);
}

int car_read_road(car_road_info *out) {
  memset(out, 0, sizeof *out);
  if (!P.ready || !P.m) return 0;
  out->odo = MF(P.m + 0x970u);
  out->sx = MF(P.m + 0x96cu);
  out->sx_min = MF(P.m + 0x97cu);
  out->sx_max = MF(P.m + 0x980u);
  if (!isfinite(out->odo) || !isfinite(out->sx) || !isfinite(out->sx_min) || !isfinite(out->sx_max) || out->sx_max <= out->sx_min + 500.0f) {
    out->odo = 0.0f;
    out->sx = 0.0f;
    out->sx_min = -4500.0f;
    out->sx_max = 4500.0f;
    for (int i = 0; i < CAR_ROAD_AHEAD; ++i) out->lo[i] = out->sx_min, out->hi[i] = out->sx_max;
    return 0;
  }
  read_road_ahead(out, 0.0f);
  uint16_t p0 = road_phi_ahead(0.0f);
  const uint16_t yaw = (uint16_t)(M16(P.m + 0xa94u) + 0x8000u);
  out->nose = phi_diff_rad(p0, yaw);
  out->nose_rate = fmaxf(-4.0f, fminf(4.0f, phi_diff_rad(P.ai_yaw, yaw) * 60.0f));
  P.ai_yaw = yaw;
  out->valid = 1;
  return 1;
}

int car_road_own(float *odo, float *sx) {
  if (!P.ready || !P.m) return 0;
  *odo = MF(P.m + 0x970u), *sx = MF(P.m + 0x96cu);
  return isfinite(*odo) && isfinite(*sx);
}
#ifndef FURA_LITE
int car_road_from(float odo, float sx, car_road_info *out) {
  memset(out, 0, sizeof *out);
  if (!P.ready || !P.m || !isfinite(MF(P.m + 0x970u))) return 0;
  out->odo = odo, out->sx = sx;
  read_road_ahead(out, odo - MF(P.m + 0x970u));
  out->sx_min = out->lo[0], out->sx_max = out->hi[0], out->valid = 1;
  return 1;
}
#if defined(RCF_ALL) && RCF_ALL
int car_road_place(float odo, float sx, float *x, float *z, float *yaw) {
  road_place at;
  float lo, hi;
  if (!P.ready || !P.m) return 0;
  road_sect(odo, &at, &lo, &hi);
  sx = fmaxf(lo, fminf(hi, sx));
  *x = (at.z + at.rz * sx) * 0.01f, *z = (at.x + at.rx * sx) * 0.01f; /* (the course's x is the world's z) */
  *yaw = atan2f(at.rx, -at.rz);
  return isfinite(*x) && isfinite(*z) && isfinite(*yaw);
}
int car_road_find(float x, float z, float *odo, float *sx) {
  const float px = z * 100.0f, pz = x * 100.0f;
  float o = *odo;
  if (!P.ready || !P.m) return 0;
  for (int i = 0; i < 16; ++i) { /* (along the road's direction there, till nothing is left) */
    road_place at;
    float lo, hi;
    road_sect(o, &at, &lo, &hi);
    const float dx = px - at.x, dz = pz - at.z, on = dz * at.rx - dx * at.rz;
    if (!isfinite(on)) return 0;
    if (fabsf(on) < 50.0f) {
      const float across = dx * at.rx + dz * at.rz;
      if (across < lo - 5000.0f || across > hi + 5000.0f) return 0;
      *odo = o, *sx = across;
      return 1;
    }
    o += on;
  }
  return 0;
}
#else
int car_road_find(float x, float z, float *odo, float *sx) { (void)x, (void)z, (void)odo, (void)sx; return 0; }
int car_road_place(float odo, float sx, float *x, float *z, float *yaw) { (void)odo, (void)sx, (void)x, (void)z, (void)yaw; return 0; }
#endif
#endif

int car_read_traffic_road(car_ai_obs *out, int max_out) {
  if (!P.ready || !P.gen || !out || max_out <= 0) return 0;
  int n = 0;
  for (int i = 0; i < CAR_TRAFFIC && n < max_out; ++i) {
    if (!M8(P.gen + 0x4a6cu + (uint32_t)i)) {
      P.traffic_odo[i] = 0.0f;
      continue;
    }
    uint32_t oc = P.gen + 0xbcu + (uint32_t)i * 0x618u;
    float odo = MF(oc + 0x3c0u);
    float sx = MF(oc + 0x3bcu);
    float spd = fabsf(MF(oc + 0x4ecu)) * 0.001f;
    if (!isfinite(odo) || !isfinite(sx)) continue;
    if (!isfinite(spd) || spd < 5.0f || spd > 60.0f) spd = 19.0f;
    /* its real speed, from how far it came since the last step: the one it has stored is not true while it is pushed */
    const float mv = (odo - P.traffic_odo[i]) * 0.06f;
    if (P.traffic_odo[i] == 0.0f || mv < -10.0f || mv > 110.0f) P.traffic_mps[i] = spd; /* (new, or put elsewhere) */
    else if (!P.traffic_read) P.traffic_mps[i] += (mv - P.traffic_mps[i]) * 0.3f;
    P.traffic_odo[i] = odo;
    spd = P.traffic_mps[i];
    const int mdl = P.traffic_model[i], big = mdl == CAR_TRAFFIC_KZH100G || mdl == CAR_TRAFFIC_TRUCK; /* (their outlines, 8 corners at +0xb4: 4.3 x 1.6 m, 4.7 x 1.8, 6.6 x 2.4, 3.4 x 1.4) */
    out[n].odo = odo;
    out[n].sx = sx;
    out[n].speed_mps = spd;
    out[n].half_w_mm = big ? 1250.0f : 1020.0f;
    out[n].len_mm = big ? 6300.0f : 5000.0f; /* (from its middle to where our nose touches it, less half of ours, twice) */
    out[n].kind = 0;
    out[n].seat = -1;
    n++;
  }
  P.traffic_read = 1;
  return n;
}
