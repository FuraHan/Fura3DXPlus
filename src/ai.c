#include "ai.h"
#include "cardb.h"
#include <math.h>
#include <string.h>

typedef struct {
  float speed_cap_mps;   /* straight-line target speed (m/s) */
  float lat_g_max;       /* WMMT arcade cornering lateral accel limit (m/s^2) */
  float traffic_margin;  /* extra lateral clearance around traffic (mm) */
  float wall_margin_mm;  /* minimum emergency distance kept from guardrails (mm) */
  int react_frames;      /* baseline lane re-eval cadence when clear (frames @ 60 Hz) */
  float block_aggr;      /* 0..1 defensive blocking / battle pinch tendency */
  float draft_aggr;      /* 0..1 slipstream & slingshot tendency */
  float apex_bias;       /* 0..1 inside-apex cutting factor on real corners */
  float cruise_lat_mps;  /* max lateral lane-change speed on open highway (m/s) */
  float dodge_lat_mps;   /* max lateral lane-change speed during emergency dodge (m/s) */
} ai_profile;

/* 5 Story-calibrated difficulty profiles: EASY (winnable) -> ACE (Story Boss / Wangan King pace)
 * Zero artificial sine-wave wander on any tier: every lane change is purposeful (apex, dodge, draft, pass, or block). */
static const ai_profile PROFILES[AI_DIFF_COUNT] = {
  /* EASY   */ {  78.0f, 21.0f, 1150.0f, 1300.0f, 12, 0.05f, 0.35f, 0.28f, 2.2f, 6.2f },
  /* NORMAL */ {  86.0f, 26.5f,  920.0f, 1150.0f,  9, 0.35f, 0.65f, 0.48f, 2.5f, 7.0f },
  /* HARD   */ {  96.0f, 32.5f,  740.0f, 1000.0f,  7, 0.65f, 0.85f, 0.68f, 2.8f, 7.8f },
  /* EXPERT */ { 105.0f, 38.0f,  600.0f,  900.0f,  5, 0.85f, 0.95f, 0.82f, 3.1f, 8.6f },
  /* ACE    */ { 118.0f, 44.0f,  480.0f,  820.0f,  4, 0.95f, 1.00f, 0.92f, 3.4f, 9.4f },
};

static const char *const DIFF_NAMES[AI_DIFF_COUNT] = {
  "EASY", "NORMAL", "HARD", "EXPERT", "ACE"
};

const char *ai_diff_name(int diff) {
  if (diff < 0) diff = 0;
  if (diff >= AI_DIFF_COUNT) diff = AI_DIFF_COUNT - 1;
  return DIFF_NAMES[diff];
}

const char *ai_style_name(const ai_slot *a) {
  if (!a) return "CALM/SMOOTH";
  if (a->aggression >= 0.5f) return a->smoothness >= 0.5f ? "AGGR/SMOOTH" : "AGGR/ROUGH";
  return a->smoothness >= 0.5f ? "CALM/SMOOTH" : "CALM/ROUGH";
}

static unsigned xorshift(unsigned *s) {
  unsigned x = *s ? *s : 0x27D4EB2Du;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  *s = x;
  return x;
}

static float clampf(float v, float lo, float hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

static float smoothstepf(float edge0, float edge1, float x) {
  float t = clampf((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

static float rand01(unsigned *rng) {
  return (float)(xorshift(rng) & 0xFFFFu) / 65535.0f;
}

void ai_reset(ai_slot *a, int seat, int difficulty, int boost_on, unsigned seed) {
  memset(a, 0, sizeof *a);
  a->seat = seat;
  a->diff = difficulty < 0 ? 0 : difficulty >= AI_DIFF_COUNT ? AI_DIFF_COUNT - 1 : difficulty;
  a->boost_on = boost_on != 0;
  a->rng = seed ^ (unsigned)(seat * 2654435761u + 0x9E3779B9u);
  /* Mix extra steps so consecutive seeds produce distinct bot personalities */
  xorshift(&a->rng);
  xorshift(&a->rng);
  a->personality = rand01(&a->rng) * 2.0f - 1.0f;  /* -1..+1 straightaway/overall pace flair */
  a->corner_flair = rand01(&a->rng) * 2.0f - 1.0f; /* -1..+1 independent cornering bravery vs caution */
  /* Stagger preferred open-highway lanes across seats so cars fan out instead of forming a conga line */
  static const float SEAT_LANE[4] = { -0.55f, 0.55f, -0.15f, 0.25f };
  a->pref_lane = clampf(SEAT_LANE[seat & 3] + (rand01(&a->rng) - 0.5f) * 0.55f, -0.82f, 0.82f);
  a->overtake_pref = (xorshift(&a->rng) & 1u) ? 1 : -1;
  /* Randomized human-like VS archetypes every race:
   * - smoothness (0=Rough/Snappy late-braker & decisive lane snaps, 1=Smooth/Silky early-apex)
   * - aggression (0=Calm/Patient wide-margin, 1=Aggressive tight-slicer, blocker & side-pincher) */
  float s_raw = rand01(&a->rng);
  float g_raw = rand01(&a->rng);
  if (a->diff == AI_EASY) {
    a->smoothness = clampf(0.15f + 0.70f * s_raw, 0.0f, 1.0f);
    a->aggression = clampf(0.05f + 0.55f * g_raw, 0.0f, 1.0f);
  } else if (a->diff == AI_NORMAL) {
    a->smoothness = clampf(0.10f + 0.85f * s_raw, 0.0f, 1.0f);
    a->aggression = clampf(0.15f + 0.70f * g_raw, 0.0f, 1.0f);
  } else if (a->diff == AI_HARD) {
    a->smoothness = s_raw;
    a->aggression = clampf(0.25f + 0.75f * g_raw, 0.0f, 1.0f);
  } else {
    a->smoothness = s_raw;
    a->aggression = clampf(0.35f + 0.65f * g_raw, 0.0f, 1.0f);
  }
  /* Impatient/aggressive bots pull out to race side-by-side earlier; patient bots draft closer before slingshot */
  a->pass_dist_m = 13.0f + 7.5f * a->aggression + 3.5f * rand01(&a->rng);
}

/* Project a world position (display units: 1 unit = 0.1 m) into car local frame for oncoming traffic:
 * out_dz = meters ahead (+ forward, - behind)
 * out_dx = meters lateral in WMMT road sx convention (+ RIGHT = -body.x, - LEFT = +body.x!) */
static void project_local_sx(const float body[16], const float other[16], float *out_dz, float *out_dx) {
  float rx = (other[12] - body[12]) * 0.1f;
  float ry = (other[13] - body[13]) * 0.1f;
  float rz = (other[14] - body[14]) * 0.1f;
  *out_dz = rx * body[8] + ry * body[9] + rz * body[10];
  *out_dx = -(rx * body[0] + ry * body[1] + rz * body[2]);
}

void ai_step(ai_slot *a, const car_state *c, const car_road_info *road,
             const car_ai_obs *obs, int n_obs,
             car_input *in, float *out_sx, float *out_bias, float *out_urgency) {
  memset(in, 0, sizeof *in);
  *out_bias = 0.0f;
  if (out_urgency) *out_urgency = 0.0f;
  const ai_profile *pr = &PROFILES[a->diff];

  float odo = road && road->valid ? road->odo : 0.0f;
  float sx = road && road->valid ? road->sx : 0.0f;
  float sx_min = road && road->valid ? road->sx_min : -4200.0f;
  float sx_max = road && road->valid ? road->sx_max : 4200.0f;
  float road_w = sx_max - sx_min;

  /* Emergency bounds (tight clearance for traffic dodges / hairpins) vs Cruise bounds:
   * CMcPilot::Drive applies built-in wall repulsion inside 2000 mm of sx_min/sx_max!
   * Keeping open-highway cruise targets outside ~1950 mm prevents ai.c and CMcPilot from fighting. */
  float wall_m = pr->wall_margin_mm * (1.10f - 0.18f * a->aggression + 0.08f * a->smoothness);
  float lo = sx_min + wall_m;
  float hi = sx_max - wall_m;
  if (lo > hi) lo = hi = 0.5f * (sx_min + sx_max);
  float mid = 0.5f * (lo + hi);
  float half_w = 0.5f * (hi - lo);

  float cruise_m = wall_m;
  if (road_w > 5200.0f) {
    float safe_m = fminf(1950.0f, 0.5f * (road_w - 1400.0f));
    if (safe_m > cruise_m) cruise_m = safe_m;
  }
  float lo_cruise = sx_min + cruise_m;
  float hi_cruise = sx_max - cruise_m;
  if (lo_cruise > hi_cruise) lo_cruise = hi_cruise = mid;
  float half_w_cruise = 0.5f * (hi_cruise - lo_cruise);

  /* Countdown / pre-race: hold straight in current lane, rev smoothly near GO */
  if (c->race.play_state != 2 || c->race.countdown > 0.0f) {
    a->target_sx = a->desired_sx = clampf(sx, lo_cruise, hi_cruise);
    a->k_filt = 0.0f;
    *out_sx = a->target_sx;
    in->throttle = c->race.countdown > 0.0f && c->race.countdown < 1.6f ? 0.95f : 0.0f;
    return;
  }

  /* Post-finish coast */
  if (c->race.over) {
    a->target_sx += (mid - a->target_sx) * 0.05f;
    *out_sx = a->target_sx;
    in->throttle = 0.0f;
    in->brake = c->speed > 15.0f ? 0.45f : 0.0f;
    return;
  }

  float v = c->speed > 0.0f ? c->speed : 0.0f; /* m/s */
  a->ticks++;
  a->speed_sum += v;
  if (v > a->speed_peak) a->speed_peak = v;
  if (c->effect.spark > 0.1f) a->wall_ticks++;
  /* Edge-triggered impact telemetry (prevents latched c->impact on seats 2P..4P from counting every frame) */
  if (a->hit_cd > 0) a->hit_cd--;
  if (c->impact > 6.5f && a->hit_cd == 0) {
    a->traffic_hits++;
    a->hit_cd = 30;
  }
  /* Steering stability telemetry (mean |steer| and left/right reversal count) */
  float cur_st = c->steer;
  a->steer_abs_sum += fabsf(cur_st);
  if (fabsf(cur_st) > 0.025f) {
    int dir = cur_st > 0.0f ? 1 : -1;
    if (a->steer_dir != 0 && dir != a->steer_dir) a->steer_revs++;
    a->steer_dir = dir;
  }
  a->prev_steer = cur_st;

  /* ---- Layer 1: Story-Calibrated Cornering Speed & Smooth Curvature-Proportional Apex ----
   * Curvature sign verified from CMcPilot: k > 0 = LEFT turn (inside apex = -sx / lo),
   * k < 0 = RIGHT turn (inside apex = +sx / hi). */
  float k_near = road && road->valid ? fabsf(road->k_near) : 0.0f;
  float k_mid = road && road->valid ? fabsf(road->k_mid) : 0.0f;
  float k_far = road && road->valid ? fabsf(road->k_far) : 0.0f;
  /* Rough/aggressive bots brake later (focus on k_near/k_mid); smooth bots anticipate k_far earlier */
  float mid_w = 0.78f + 0.14f * a->smoothness;
  float far_w = k_far > 0.0080f ? (0.48f + 0.16f * a->smoothness) : 0.25f;
  float k_eff = fmaxf(k_near, fmaxf(k_mid * mid_w, k_far * far_w));

  /* Effective lateral grip: Story-NPC WMMT physics (~3.0-4.4 G) with independent cornering flair
   * so drivers of the same tier naturally excel on different corners & straights instead of cloning each other! */
  float flair_k = a->diff >= AI_EXPERT ? 0.055f : 0.075f;
  float style_grip = 1.0f + 0.05f * a->aggression + flair_k * a->corner_flair;
  float lat_g = pr->lat_g_max * style_grip;
  float v_corner = k_eff > 0.0006f ? sqrtf(lat_g / k_eff) : 140.0f;
  /* Only trim extreme hairpins (C1 Ginza / Hakone switchbacks, radius < 85 m) */
  if (k_eff > 0.0115f) v_corner *= 0.90f + 0.04f * a->aggression;

  /* Filtered signed curvature -> smooth apex ramp (ZERO binary ±3.2 m jump on gentle sweeps!)
   * On open straights (|k_filt| < 0.0016), settle cleanly toward each driver's preferred highway lane
   * instead of stacking all 4 cars single-file down the center! */
  float k_signed = 0.0f;
  if (road && road->valid) {
    k_signed = fabsf(road->k_near) >= fabsf(road->k_mid) * 0.85f ? road->k_near : road->k_mid;
  }
  a->k_filt += (k_signed - a->k_filt) * 0.16f;
  float k_abs = fabsf(a->k_filt);
  float apex_blend = smoothstepf(0.0016f, 0.0052f, k_abs);
  float hold_sx = clampf(a->desired_sx, lo_cruise, hi_cruise);
  float pref_sx = clampf(mid + a->pref_lane * half_w_cruise, lo_cruise, hi_cruise);
  float apex_sx = apex_blend < 0.15f ? pref_sx : hold_sx;
  if (apex_blend > 0.01f && half_w_cruise > 300.0f) {
    float inside_dir = a->k_filt > 0.0f ? -1.0f : 1.0f;
    /* In tighter corners (k_abs > 0.0055), allow dipping closer to the inside guardrail */
    float tight = smoothstepf(0.0045f, 0.0085f, k_abs);
    float apex_lo = lo_cruise + (lo - lo_cruise) * tight;
    float apex_hi = hi_cruise + (hi - hi_cruise) * tight;
    float apex_hw = 0.5f * (apex_hi - apex_lo);
    /* Drivers vary slightly in how aggressively they clip the inner curb vs carry wider exit speed */
    float apex_k = clampf(pr->apex_bias * (0.82f + 0.14f * a->smoothness + 0.10f * a->corner_flair), 0.15f, 0.96f);
    float full_apex = clampf(mid + inside_dir * apex_hw * apex_k, apex_lo, apex_hi);
    apex_sx = hold_sx + (full_apex - hold_sx) * apex_blend;
  }

  /* ---- Layer 2: Native Road-Space Human-Like VS Battle Strategy (No Pack Ping-Pong!) ---- */
  int lead_rival = -1, chase_rival = -1, side_rival = -1;
  float lead_dz = 1e9f, lead_sx = mid;
  float chase_dz = -1e9f, chase_sx = mid, chase_v = 0.0f;
  float side_sx = mid, side_gap = 1e9f;
  float worst_gap = 0.0f; /* negative = trailing behind leader */
  int have_rival = 0;

  for (int i = 0; i < n_obs; ++i) {
    if (obs[i].kind != 1 || obs[i].seat == a->seat) continue;
    have_rival = 1;
    float rdz = (obs[i].odo - odo) * 0.001f; /* meters ahead (+ = rival ahead of us) */
    if (rdz > 2.5f && rdz < lead_dz) {
      lead_dz = rdz;
      lead_sx = obs[i].sx;
      lead_rival = i;
    }
    if (rdz < -2.5f && rdz > chase_dz) {
      chase_dz = rdz;
      chase_sx = obs[i].sx;
      chase_v = obs[i].speed_mps;
      chase_rival = i;
    }
    if (rdz >= -3.8f && rdz <= 3.8f) {
      float sg = fabsf(obs[i].sx - sx);
      if (sg < side_gap) {
        side_gap = sg;
        side_sx = obs[i].sx;
        side_rival = i;
      }
    }
    if (-rdz < worst_gap) worst_gap = -rdz;
  }
  for (int i = 0; i < CAR_RIVALS; ++i) {
    if (!c->race.vs_on[i]) continue;
    have_rival = 1;
    float g = -c->race.vs_gap[i];
    if (g < worst_gap) worst_gap = g;
  }

  /* Scan closest traffic threat in our current lane first so emergency safety always overrides VS moves */
  float cur_lane_ttc = 99.0f;
  float margin_mm = pr->traffic_margin * (1.22f - 0.42f * a->aggression);
  const float MY_HALF_W = 940.0f;
  for (int i = 0; i < n_obs; ++i) {
    if (obs[i].kind != 0) continue;
    float dz = (obs[i].odo - odo) * 0.001f;
    if (dz < -3.0f || dz > 170.0f) continue;
    float danger_mm = MY_HALF_W + obs[i].half_w_mm + margin_mm;
    if (fabsf(sx - obs[i].sx) < danger_mm) {
      float rel_v = fmaxf(v - obs[i].speed_mps, 6.0f);
      float ttc = fmaxf(dz - obs[i].len_mm * 0.001f, 0.05f) / rel_v;
      if (ttc < cur_lane_ttc) cur_lane_ttc = ttc;
    }
  }
  int emergency_dodge = (cur_lane_ttc < 1.90f);

  float eff_draft = clampf(pr->draft_aggr * (0.70f + 0.50f * a->aggression), 0.0f, 1.0f);
  float eff_block = clampf(pr->block_aggr * (0.35f + 0.90f * a->aggression), 0.0f, 1.0f);
  float tactical_sx = apex_sx;
  float tactical_weight = apex_blend > 0.05f ? (0.35f + 0.85f * apex_blend) : 0.25f;
  int strategic_move = 0; /* 1 when committing to a deliberate VS overtake/block/pinch */

  if (a->overtake_hold > 0) a->overtake_hold--;
  if (a->block_hold > 0) a->block_hold--;
  if (a->block_cd > 0) a->block_cd--;
  if (a->lane_hold > 0) a->lane_hold--;

  if (emergency_dodge) {
    a->block_hold = 0;
  }

  if (lead_rival >= 0 && lead_dz < 55.0f) {
    float r_sx = clampf(lead_sx, lo_cruise, hi_cruise);
    if (!a->draft_valid) {
      a->draft_sx_filt = r_sx;
      a->draft_valid = 1;
    } else {
      a->draft_sx_filt += (r_sx - a->draft_sx_filt) * 0.12f;
    }
    if (lead_dz > a->pass_dist_m && eff_draft > 0.25f && k_near < 0.0045f) {
      /* Smooth slipstream: only pull into wake if reasonably aligned (< 2.8 m off-line);
       * drivers far in another lane keep their own fast line instead of everyone queueing single-file! */
      float d_wake = fabsf(a->draft_sx_filt - sx);
      if (d_wake > 450.0f && d_wake < 2800.0f) {
        tactical_sx = a->draft_sx_filt;
        tactical_weight = 0.62f * eff_draft;
      } else if (d_wake <= 450.0f) {
        tactical_sx = hold_sx;
        tactical_weight = 0.55f;
      }
    } else if (lead_dz <= a->pass_dist_m) {
      /* Decisive slingshot pass: commit once; when both sides have room, use driver's natural overtake bias
       * so trailing rivals split left AND right around a leader instead of copying the same gap! */
      if (a->overtake_hold <= 0) {
        float room_right = hi_cruise - r_sx;
        float room_left = r_sx - lo_cruise;
        if (room_right > 2500.0f && room_left > 2500.0f) a->overtake_side = a->overtake_pref;
        else a->overtake_side = room_right >= room_left ? 1 : -1;
        a->overtake_hold = 60;
      }
      tactical_sx = clampf(r_sx + (float)a->overtake_side * 2650.0f, lo, hi);
      tactical_weight = 1.30f;
      strategic_move = 1;
    }
  } else {
    a->draft_valid = 0;
    /* Deliberate human-like VS defense: ONE committed block or side-pinch with cooldown (never 60 Hz swerve!) */
    if (a->block_hold > 0) {
      if (chase_rival < 0 && side_rival < 0) {
        a->block_hold = 0;
      } else {
        tactical_sx = clampf(a->block_sx, lo_cruise, hi_cruise);
        tactical_weight = 1.15f * eff_block;
        strategic_move = 1;
      }
    } else if (!emergency_dodge && a->block_cd <= 0 && k_near < 0.0042f && eff_block > 0.22f) {
      if (chase_rival >= 0 && chase_dz > -22.0f && chase_dz < -3.0f && chase_v >= v - 2.5f && fabsf(chase_sx - sx) < 3400.0f) {
        /* Commit ONE clean defensive block across the closing rival's passing line */
        a->block_sx = clampf(chase_sx, lo_cruise, hi_cruise);
        a->block_hold = 38 + (int)(20.0f * a->aggression);
        a->block_cd = 105 - (int)(35.0f * a->aggression);
        tactical_sx = a->block_sx;
        tactical_weight = 1.15f * eff_block;
        strategic_move = 1;
      } else if (side_rival >= 0 && a->diff >= AI_HARD && a->aggression > 0.62f && side_gap < 2550.0f && side_gap > 1650.0f) {
        /* Aggressive WMMT side-by-side pinch/squeeze when door-to-door on open road */
        float push_dir = side_sx > sx ? 1.0f : -1.0f;
        a->block_sx = clampf(sx + push_dir * 650.0f, lo_cruise, hi_cruise);
        a->block_hold = 24;
        a->block_cd = 95;
        tactical_sx = a->block_sx;
        tactical_weight = 1.05f;
        strategic_move = 1;
      }
    }
  }

  /* Junction branch commitment: cleanly pick left/right branch during vote (state 1) AND hold
   * the decided branch side through states 2 (LEFT) / 3 (RIGHT) until clear of the fork divider! */
  int jct_commit = 0;
  if (c->race.jct_state == 1) {
    if (a->jct_side == 0) a->jct_side = (xorshift(&a->rng) & 1u) ? 1 : -1;
    tactical_sx = clampf(mid + (float)a->jct_side * half_w_cruise * 0.72f, lo_cruise, hi_cruise);
    tactical_weight = 2.4f;
    jct_commit = 1;
    strategic_move = 1;
  } else if (c->race.jct_state == 2 || c->race.jct_state == 3) {
    a->jct_side = (c->race.jct_state == 2) ? -1 : 1;
    tactical_sx = clampf(mid + (float)a->jct_side * half_w_cruise * 0.78f, lo, hi);
    tactical_weight = 3.4f;
    jct_commit = 1;
    strategic_move = 1;
  } else {
    a->jct_side = 0;
  }

  /* ---- Layer 3: Curve-Invariant 11-Lane + Current-Lane Traffic Dodger with Dwell Hysteresis ---- */
  if (cur_lane_ttc < 2.3f || jct_commit) {
    a->react_timer = 0;
    a->lane_hold = 0;
  }

  int all_lanes_blocked = 1;
  int tight_corner = (k_abs > 0.0050f);
  float lane_lo = (emergency_dodge || tight_corner) ? lo : lo_cruise;
  float lane_hi = (emergency_dodge || tight_corner) ? hi : hi_cruise;

  if (--a->react_timer <= 0) {
    a->react_timer = pr->react_frames;
    float cur_cand_sx = clampf(a->desired_sx, lane_lo, lane_hi);
    float cur_score = -1e9f;
    int cur_blocked = 1;
    float best_score = -1e9f;
    float best_sx = cur_cand_sx;
    const int N_LANES = 11;

    /* Candidate 0 = stay in our committed lane (cur_cand_sx); candidates 1..N_LANES = full road sweep */
    for (int li = 0; li <= N_LANES; ++li) {
      float cand_sx;
      if (li == 0) {
        cand_sx = cur_cand_sx;
      } else {
        float f = N_LANES > 1 ? (float)(li - 1) / (float)(N_LANES - 1) : 0.5f;
        cand_sx = lane_lo + (lane_hi - lane_lo) * f;
      }
      float score = 0.0f;
      int blocked = 0;

      /* Score against ALL highway traffic in exact road-space (odo, sx) */
      for (int i = 0; i < n_obs; ++i) {
        if (obs[i].kind != 0) continue;
        float dz = (obs[i].odo - odo) * 0.001f;
        if (dz < -6.0f || dz > 180.0f) continue;

        float danger_mm = MY_HALF_W + obs[i].half_w_mm + margin_mm;
        float lat_mm = fabsf(cand_sx - obs[i].sx);
        float rel_v = fmaxf(v - obs[i].speed_mps, 5.0f);
        float clear_dz = fmaxf(dz - obs[i].len_mm * 0.001f, 0.05f);
        float ttc = clear_dz / rel_v;

        if (lat_mm < danger_mm) {
          if (li == 0 && dz > 0.0f && dz < 25.0f) a->traffic_close++;
          float prox = 1.0f - lat_mm / danger_mm;
          if (dz <= 5.5f && dz >= -5.5f) {
            score -= 220.0f * (0.5f + 0.5f * prox);
            blocked = 1;
          } else if (clear_dz < 8.5f && dz > -2.5f) {
            /* Traffic car right ahead of our nose (even if speed-matched at ~100 km/h): mark blocked! */
            score -= (140.0f / (clear_dz * 0.18f + 0.45f)) * (0.55f + 0.45f * prox);
            blocked = 1;
          } else if (ttc < 3.4f) {
            score -= (58.0f / (ttc + 0.14f)) * (0.45f + 0.55f * prox);
            if (ttc < 1.25f) blocked = 1;
          } else {
            score -= (10.0f / (ttc + 0.5f)) * prox;
          }
        }

        /* Path-clearance check: penalize crossing through a nearby car between cur_sx and cand_sx */
        if (dz > -3.5f && dz < 28.0f && ttc < 0.80f) {
          float seg_lo = fminf(sx, cand_sx) - (MY_HALF_W + obs[i].half_w_mm * 0.85f);
          float seg_hi = fmaxf(sx, cand_sx) + (MY_HALF_W + obs[i].half_w_mm * 0.85f);
          if (obs[i].sx > seg_lo && obs[i].sx < seg_hi && fabsf(sx - obs[i].sx) > danger_mm * 0.7f) {
            score -= 95.0f / (ttc + 0.12f);
          }
        }
      }

      /* Oncoming traffic (Hakone 2-way roads) */
      for (int i = 0; i < c->n_oncomer; ++i) {
        float odz, odx;
        project_local_sx(c->body, c->oncomer[i].body, &odz, &odx);
        if (odz < -3.0f || odz > 165.0f) continue;
        float cand_dx_m = (cand_sx - sx) * 0.001f;
        float lat_m = fabsf(cand_dx_m - odx);
        float danger_m = 2.5f + margin_mm * 0.001f;
        if (lat_m < danger_m) {
          float ttc = fmaxf(odz - 5.0f, 0.08f) / fmaxf(v + 20.0f, 25.0f);
          if (ttc < 3.2f) {
            score -= 68.0f / (ttc + 0.14f);
            if (ttc < 1.3f) blocked = 1;
          }
        }
      }

      /* Respect side-by-side rival racers cleanly (unless actively pinching on aggressive block) */
      if (a->block_hold <= 0) {
        for (int i = 0; i < n_obs; ++i) {
          if (obs[i].kind != 1 || obs[i].seat == a->seat) continue;
          float rdz = (obs[i].odo - odo) * 0.001f;
          if (rdz > -5.5f && rdz < 6.0f) {
            float r_gap = fabsf(cand_sx - obs[i].sx);
            float r_lim = 2350.0f - 350.0f * a->aggression;
            if (r_gap < r_lim) score -= 24.0f * (1.0f - r_gap / r_lim);
          }
        }
      }

      /* Keep clear of the concrete fork splitter once a junction branch is decided (state 2=L, 3=R) */
      if ((c->race.jct_state == 2 || c->race.jct_state == 3) && a->jct_side != 0) {
        float side_pos = (cand_sx - mid) * (float)a->jct_side;
        if (side_pos < 950.0f) {
          score -= side_pos < 0.0f ? 260.0f : (950.0f - side_pos) * 0.14f;
          if (side_pos < 250.0f) blocked = 1;
        }
      }

      if (!blocked) all_lanes_blocked = 0;

      /* Tactical goal affinity (smooth apex, slipstream, slingshot, deliberate block, or junction) */
      float dtact = fabsf(cand_sx - tactical_sx) * 0.001f;
      score -= dtact * 1.45f * tactical_weight;

      /* Strong lane-stability bias: prefer holding straight rather than making minor unnecessary lane shifts */
      float dcur = fabsf(cand_sx - cur_cand_sx) * 0.001f;
      float hyst = (0.55f + 0.65f * a->smoothness) * (emergency_dodge ? 0.25f : strategic_move ? 0.45f : 1.0f);
      score -= dcur * hyst;

      if (li == 0) {
        cur_score = score;
        cur_blocked = blocked;
      }
      if (score > best_score) {
        best_score = score;
        best_sx = cand_sx;
      }
    }

    /* Commit to a new lane ONLY when truly warranted (avoids 60 Hz micro-lane flipping on open straights!) */
    int want_switch = 0;
    if (emergency_dodge || cur_blocked || jct_commit) {
      want_switch = 1;
    } else if (a->lane_hold <= 0) {
      float switch_margin = strategic_move ? 0.55f : (apex_blend > 0.25f ? 0.85f : (1.80f + 1.80f * a->smoothness));
      if (best_score > cur_score + switch_margin && fabsf(best_sx - cur_cand_sx) > 350.0f) {
        want_switch = 1;
      }
    }

    if (want_switch) {
      a->desired_sx = best_sx;
      if (!emergency_dodge && !jct_commit) {
        a->lane_hold = strategic_move ? 12 : (18 + (int)(20.0f * a->smoothness));
      }
    } else {
      a->desired_sx = cur_cand_sx;
    }
  } else {
    all_lanes_blocked = 0;
    a->desired_sx = clampf(a->desired_sx, lane_lo, lane_hi);
  }

  /* ---- Stuck Awareness & Unstuck Escape (Traffic-Car Pins + Fork Divider / Wall Wedges) ---- */
  if (road && road->valid && a->last_odo > 1.0f && odo >= a->last_odo - 5000.0f && odo < a->last_odo + 20000.0f) {
    float raw_prog = (odo - a->last_odo) * 0.001f * 60.0f;
    if (raw_prog < 0.0f) raw_prog = 0.0f;
    a->prog_mps += (raw_prog - a->prog_mps) * 0.25f;
  } else {
    a->prog_mps = v;
  }
  if (road && road->valid) a->last_odo = odo;

  if (a->escape_cool > 0) {
    if (--a->escape_cool == 0) a->escape_tries = 0;
  }

  float expected_v = fminf(pr->speed_cap_mps, v_corner);
  int pin_obs = -1;
  float pin_clear_dz = 99.0f;
  for (int i = 0; i < n_obs; ++i) {
    if (obs[i].kind != 0) continue;
    float dz = (obs[i].odo - odo) * 0.001f;
    if (dz < -1.0f || dz > 14.5f) continue;
    float clear_dz = dz - obs[i].len_mm * 0.001f;
    if (clear_dz > 7.5f) continue;
    if (fabsf(sx - obs[i].sx) < MY_HALF_W + obs[i].half_w_mm + 450.0f &&
        v < obs[i].speed_mps + 12.0f && v < expected_v * 0.76f && v < 48.0f) {
      if (clear_dz < pin_clear_dz) {
        pin_clear_dz = clear_dz;
        pin_obs = i;
      }
    }
  }

  int severe_stall = (a->ticks > 110) && ((v < 11.0f) || (a->prog_mps < 9.0f && expected_v > 28.0f));
  int wall_wedge = (a->ticks > 110) &&
                   (((c->effect.spark > 0.08f || c->wall_hit > 0.05f) && v < expected_v * 0.70f && v < 54.0f) ||
                    (v < 22.0f && expected_v > 34.0f) ||
                    (a->prog_mps < 15.0f && expected_v > 34.0f));

  if (a->escape_frames <= 0) {
    if (severe_stall) a->stuck_frames += 2;
    else if (a->ticks > 110 && (pin_obs >= 0 || wall_wedge)) a->stuck_frames += 1;
    else if (a->stuck_frames > 0) a->stuck_frames = a->stuck_frames > 2 ? a->stuck_frames - 2 : 0;

    if (a->stuck_frames >= 20) {
      /* Score left (-1) vs right (+1) escape corridors avoiding guardrails, dividers, and side traffic */
      float score_l = (sx - sx_min) * 0.001f;
      float score_r = (sx_max - sx) * 0.001f;
      if (pin_obs >= 0) {
        score_l = ((obs[pin_obs].sx - obs[pin_obs].half_w_mm) - (sx_min + 550.0f)) * 0.001f;
        score_r = ((sx_max - 550.0f) - (obs[pin_obs].sx + obs[pin_obs].half_w_mm)) * 0.001f;
      }
      for (int i = 0; i < n_obs; ++i) {
        if (obs[i].kind != 0 || i == pin_obs) continue;
        float dz = (obs[i].odo - odo) * 0.001f;
        if (dz < -6.0f || dz > 22.0f) continue;
        if (obs[i].sx < sx - 400.0f) score_l -= 2.8f;
        if (obs[i].sx > sx + 400.0f) score_r -= 2.8f;
      }
      if ((c->race.jct_state == 2 || c->race.jct_state == 3) && a->jct_side != 0) {
        if (a->jct_side < 0) score_l += 5.0f;
        else score_r += 5.0f;
      }
      int dir;
      if (sx - sx_min < 2000.0f) dir = 1;
      else if (sx_max - sx < 2000.0f) dir = -1;
      else if (fabsf(score_r - score_l) < 1.2f && a->escape_tries > 0 && a->escape_dir != 0) dir = -a->escape_dir;
      else dir = (score_r >= score_l) ? 1 : -1;

      float esc_sx;
      if (pin_obs >= 0) {
        esc_sx = obs[pin_obs].sx + (float)dir * (MY_HALF_W + obs[pin_obs].half_w_mm + 950.0f);
      } else {
        esc_sx = mid + (float)dir * half_w * 0.52f;
        if (fabsf(esc_sx - sx) < 1800.0f) esc_sx = sx + (float)dir * 2400.0f;
      }
      a->escape_dir = dir;
      a->escape_sx = clampf(esc_sx, lo, hi);
      a->escape_kind = (pin_obs >= 0) ? 1 : 2;
      a->escape_frames = 54;
      a->escape_brake = (pin_obs >= 0 && pin_clear_dz < 4.5f) ? 15 : (v < 24.0f ? 10 : 12);
      if (a->escape_tries > 0) a->escape_brake += 4;
      a->escape_tries++;
      a->escape_cool = 180;
      a->escape_count++;
      a->stuck_frames = 0;
      a->block_hold = 0;
      a->lane_hold = 0;
    }
  }

  int escaping = 0;
  if (a->escape_frames > 0) {
    a->escape_frames--;
    a->escape_sx = clampf(a->escape_sx, lo, hi);
    /* Early exit once cleanly detached from traffic/divider and accelerating freely */
    if (a->escape_brake <= 0 && a->escape_frames < 36 && pin_obs < 0 &&
        c->effect.spark < 0.05f && fabsf(sx - a->escape_sx) < 750.0f &&
        v > 38.0f && cur_lane_ttc > 1.8f) {
      a->escape_frames = 0;
    } else {
      escaping = 1;
      a->desired_sx = a->escape_sx;
    }
  }

  /* ---- Velocity-Capped Lateral Trajectory Ramp (C1-smooth lane changes, zero overshoot!) ---- */
  float speed_kmh = v * 3.6f;
  float hs_damp = 1.0f - 0.28f * clampf((speed_kmh - 240.0f) / 110.0f, 0.0f, 1.0f);
  float lat_mps;
  if (escaping) {
    lat_mps = pr->dodge_lat_mps * 1.45f;
  } else if (emergency_dodge) {
    lat_mps = pr->dodge_lat_mps * (0.90f + 0.20f * a->aggression);
  } else if (strategic_move || jct_commit) {
    lat_mps = (pr->cruise_lat_mps * 1.45f) * (0.85f + 0.25f * (1.0f - a->smoothness));
  } else {
    lat_mps = pr->cruise_lat_mps * (1.15f - 0.30f * a->smoothness) * hs_damp;
  }
  float max_step_mm = lat_mps * 1000.0f * (1.0f / 60.0f);
  float err_sx = a->desired_sx - a->target_sx;
  /* Gentle proportional taper inside last 500 mm so lane arrival settles with zero overshoot */
  float prop_step = err_sx * (escaping ? 0.48f : emergency_dodge ? 0.38f : 0.16f);
  float step_mm = clampf(prop_step, -max_step_mm, max_step_mm);
  a->target_sx = clampf(a->target_sx + step_mm, escaping ? lo : lane_lo, escaping ? hi : lane_hi);

  /* Smooth emergency-only steer_bias assist when swerving past imminent traffic (< 0.90 s TTC)
   * or actively pulling out of a traffic-car pin / divider wedge */
  float bias = 0.0f;
  if (escaping) {
    float err_m = (a->escape_sx - sx) * 0.001f;
    if (fabsf(err_m) > 0.35f) bias = clampf(err_m * 0.16f, -0.36f, 0.36f);
  } else if (cur_lane_ttc < 0.90f) {
    float err_m = (a->desired_sx - sx) * 0.001f;
    if (fabsf(err_m) > 0.70f) {
      float ramp = clampf((0.90f - cur_lane_ttc) / 0.55f, 0.0f, 1.0f);
      bias = clampf(err_m * 0.09f * ramp, -0.18f, 0.18f);
    }
  }

  /* Compute steering urgency (0 = dead-straight high-speed cruise, 1 = tight corner or emergency dodge)
   * passed to car.c's CMcPilot steering stabilizer so straightaways hold razor-flat tires! */
  float urg_dodge = escaping ? 1.0f : (emergency_dodge ? clampf((1.90f - cur_lane_ttc) / 0.90f, 0.45f, 1.0f) : 0.0f);
  float urg_corner = smoothstepf(0.0012f, 0.0055f, fmaxf(k_near, k_abs));
  float urg_maneuver = (strategic_move && fabsf(a->desired_sx - sx) > 550.0f) ? 0.55f : 0.0f;
  float urgency = fmaxf(urg_dodge, fmaxf(urg_corner, urg_maneuver));
  if (out_urgency) *out_urgency = clampf(urgency, 0.0f, 1.0f);

  /* ---- Layer 4: Story-NPC Full-Throttle Drive & Organic Battle Boost ---- */
  float pace_span = a->diff >= AI_EXPERT ? 0.025f : 0.036f;
  float target_v = pr->speed_cap_mps * (0.98f + 0.035f * a->aggression + pace_span * a->personality);
  if (v_corner < target_v) target_v = v_corner;

  /* Looser Arcade Versus Boost (kicks in past 65 m behind) so natural 20-70 m gaps & breakaways develop
   * instead of welding all 4 cars bumper-to-bumper into a single clump! */
  if (a->boost_on && have_rival) {
    if (worst_gap < -65.0f) {
      float trail = clampf((-worst_gap - 65.0f) / 190.0f, 0.0f, 1.0f);
      float boost_k = a->diff <= AI_NORMAL ? 0.075f : a->diff == AI_HARD ? 0.068f : 0.060f;
      target_v *= 1.0f + trail * boost_k;
    } else if (a->diff <= AI_NORMAL && lead_rival < 0 && chase_rival >= 0 && chase_dz < -150.0f) {
      target_v *= 0.96f;
    }
  }

  /* Only brake for traffic if EVERY lane is truly walled off right ahead */
  if (all_lanes_blocked && cur_lane_ttc < 1.35f) {
    float safe_v = 26.0f + 24.0f * clampf(cur_lane_ttc, 0.0f, 1.0f);
    if (safe_v < target_v) target_v = safe_v;
  }

  /* Story-NPC 100% full-throttle control: hold full gas whenever at or below target_v,
   * except during the brief unhook pulse at the start of a stuck escape! */
  if (escaping && a->escape_brake > 0) {
    a->escape_brake--;
    if (a->escape_kind == 1 && v > 18.0f) {
      /* Pinned on a traffic car's rear bumper: briefly tap brake to create separation and swing out */
      in->throttle = 0.0f;
      in->brake = 0.42f;
    } else if (v < 16.0f) {
      /* Nearly stopped against a divider/wall: ease throttle so front wheels can turn off the snag */
      in->throttle = 0.55f;
      in->brake = 0.0f;
    } else {
      /* Wall/divider scrape at medium speed: lift & light brake to break guardrail friction */
      in->throttle = 0.0f;
      in->brake = 0.32f;
    }
  } else {
    float slip = fabsf(c->phys.slip_body);
    float dv = target_v - v;
    if (dv >= -1.2f) {
      in->throttle = 1.0f;
      float slip_lim = 0.34f - 0.06f * a->smoothness;
      if (slip > slip_lim && k_near > 0.0075f) in->throttle = 0.78f;
      in->brake = 0.0f;
    } else if (dv > -4.5f) {
      in->throttle = a->smoothness < 0.4f ? 0.35f : 0.15f;
      in->brake = 0.0f;
    } else {
      in->throttle = 0.0f;
      float brk_gain = 0.085f + 0.035f * (1.0f - a->smoothness);
      in->brake = clampf((-dv - 3.5f) * brk_gain, 0.0f, 0.95f);
    }
  }

  *out_sx = a->target_sx;
  *out_bias = bias;
}

/* Course-meta ideal Power step (14=680, 15=700, 16=720, 17=740, 18=760, 19=780, 20=800, 24=825 MAX in 3DX+)
 * Adapted directly from WMMT6 course HP meta to WMMT 3DX+'s 825 HP (34-point Full Tune) scale:
 *   C1 (ramps 0..3):                 700-720 HP (pw 15..16)
 *   New Belt Line — Ariake (ramp 4): 760 HP     (pw 18)
 *   New Belt Line — Kiba   (ramp 5): 825 HP max (pw 24, WMMT6 840 HP)
 *   Wangan (ramps 6..9):             825 HP max (pw 24, WMMT6 840 HP)
 *   Yokohane (ramps 10..13):         825 HP max (pw 24, WMMT6 840 HP)
 *   Osaka (ramp 14):                 760 HP     (pw 18)
 *   Hakone Outward/Up (ramp 15):     760 HP     (pw 18)
 *   Hakone Homeward/Down (ramp 16):  740 HP     (pw 17)
 *   Nagoya (ramp 17):                800 HP     (pw 20)
 *   Fukuoka (ramps 18..21):          740 HP     (pw 17) */
static int ai_course_ideal_pw(int course, int ramp, unsigned *rng) {
  if (ramp >= 0) {
    if (ramp <= 3) return 15 + (int)(xorshift(rng) & 1u); /* C1: 700-720 HP */
    if (ramp == 4) return 18;                             /* New Belt In - Ariake: 760 HP */
    if (ramp == 5) return 24;                             /* New Belt Out - Kiba: 825 HP (max) */
    if (ramp >= 6 && ramp <= 13) return 24;               /* Wangan & Yokohane: 825 HP (max) */
    if (ramp == 14) return 18;                            /* Osaka: 760 HP */
    if (ramp == 15) return 18;                            /* Hakone Outward (Up): 760 HP */
    if (ramp == 16) return 17;                            /* Hakone Homeward (Down): 740 HP */
    if (ramp == 17) return 20;                            /* Nagoya: 800 HP */
    if (ramp >= 18 && ramp <= 21) return 17;              /* Fukuoka: 740 HP */
  }
  /* Course-ID fallback when ramp is unknown (-1) */
  if (course == 0 || course == 1) return 15 + (int)(xorshift(rng) & 1u); /* C1: 700-720 HP */
  if (course == 2) return 18;                                            /* New Belt Ariake: 760 HP */
  if (course == 3) return 24;                                            /* New Belt Kiba: 825 HP */
  if (course == 4 || course == 5 || course == 12 || course == 13) return 24; /* Wangan / Yokohane: 825 HP */
  if (course == 6) return 20;                                            /* Nagoya: 800 HP */
  if (course == 7) return 18;                                            /* Osaka: 760 HP */
  if (course == 8) return 17;                                            /* Fukuoka: 740 HP */
  if (course == 15) return 17;                                           /* Hakone Down: 740 HP */
  if (course == 9 || course == 14) return 18;                            /* Hakone Up: 760 HP */
  return 17;
}

void ai_pick_car(int seat, int diff, int course, int ramp, int local_match, unsigned *rng,
                 unsigned long long *used_mask,
                 int *out_maker, int *out_car, int *out_color,
                 int *out_power, int *out_handling) {
  /* Build candidate list of standard cars ONLY (exclude CARDB_HIDDEN secret cars!) */
  int mk = 0, ci = 0;
  for (int tries = 0; tries < 40; ++tries) {
    int m = (int)(xorshift(rng) % (unsigned)CARDB_MAKERS);
    if (CARDB_NCARS[m] <= 0) continue;
    int c = (int)(xorshift(rng) % (unsigned)CARDB_NCARS[m]);
    int bit = m * 12 + c;
    if (bit >= 64 || !used_mask || !((*used_mask >> bit) & 1ULL) || tries > 25) {
      mk = m;
      ci = c;
      if (bit < 64 && used_mask) *used_mask |= (1ULL << bit);
      break;
    }
  }
  const cardb_car *car = &CARDB_CARS[mk][ci];
  int col = car->ncolors > 0 ? (int)(xorshift(rng) % (unsigned)car->ncolors) : 0;

  /* Difficulty-scaled tuning accuracy around the exact 3DX+ course HP meta (overshoot OR undershoot!):
   * - ACE:    razor-precise course HP meta (±0; C1 naturally splits 700/720 HP)
   * - EXPERT: ±1 step around course meta
   * - HARD:   ±2 steps over/under course meta
   * - NORMAL: ±3 steps over/under course meta
   * - EASY:   ±5 steps over/under course meta (loose — can over-power C1 or under-power Wangan!)
   * In Local Match (local_match=1), enforces 680 HP floor (pw >= 14, like original Full Tune). */
  int ideal_pw = ai_course_ideal_pw(course, ramp, rng);

  int tot_min, tot_max, err_range;
  if (local_match) {
    if (diff <= AI_EASY)        { tot_min = 28; tot_max = 31; err_range = 5; }
    else if (diff == AI_NORMAL) { tot_min = 29; tot_max = 33; err_range = 3; }
    else if (diff == AI_HARD)   { tot_min = 31; tot_max = 34; err_range = 2; }
    else if (diff == AI_EXPERT) { tot_min = 33; tot_max = 34; err_range = 1; }
    else                        { tot_min = 34; tot_max = 34; err_range = 0; }
  } else {
    if (diff <= AI_EASY)        { tot_min =  8; tot_max = 16; err_range = 5; }
    else if (diff == AI_NORMAL) { tot_min = 18; tot_max = 26; err_range = 3; }
    else if (diff == AI_HARD)   { tot_min = 26; tot_max = 32; err_range = 2; }
    else if (diff == AI_EXPERT) { tot_min = 31; tot_max = 34; err_range = 1; }
    else                        { tot_min = 34; tot_max = 34; err_range = 0; }
  }

  int span = tot_max - tot_min;
  int total = tot_min + (span > 0 ? (int)(xorshift(rng) % (unsigned)(span + 1)) : 0);
  /* Scale ideal_pw proportionally when total < 34 (low-tier NPC VS), then apply symmetric ±err_range */
  int scaled_pw = total >= 33 ? ideal_pw : (int)lroundf((float)ideal_pw * ((float)total / 34.0f));
  int err = err_range > 0 ? ((int)(xorshift(rng) % (unsigned)(2 * err_range + 1)) - err_range) : 0;
  int pw = scaled_pw + err;
  int min_pw = local_match ? 14 : 0;
  int max_pw = total < 24 ? total : 24;
  if (max_pw < min_pw) max_pw = min_pw;
  if (pw < min_pw) pw = min_pw;
  if (pw > max_pw) pw = max_pw;
  int hd = total - pw;
  if (hd < 0) hd = 0;
  if (hd > 24) hd = 24;
  if (pw + hd > 34) hd = 34 - pw;

  *out_maker = mk;
  *out_car = ci;
  *out_color = col;
  *out_power = pw;
  *out_handling = hd;
  (void)seat;
}
