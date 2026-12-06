#include "ai.h"
#include "cardb.h"
#include <math.h>
#include <string.h>

typedef struct {
  float speed_cap_mps;   /* straight-line target speed (m/s) */
  float lat_g_max;       /* WMMT arcade cornering lateral accel limit (m/s^2) */
  float traffic_margin;  /* extra lateral clearance around traffic (mm) */
  float wall_margin_mm;  /* minimum distance kept from guardrails (mm) */
  int react_frames;      /* baseline lane re-eval cadence when clear (frames @ 60 Hz) */
  float block_aggr;      /* 0..1 defensive blocking tendency */
  float draft_aggr;      /* 0..1 slipstream & slingshot tendency */
  float apex_bias;       /* 0..1 inside-apex cutting factor */
  float noise_mm;        /* base line wander amplitude for rough drivers (mm) */
  float lane_rate;       /* cruise lateral smoothing (0..1 per tick) */
  float dodge_rate;      /* emergency traffic-dodge lateral gain (0..1 per tick) */
} ai_profile;

/* 5 Story-calibrated difficulty profiles: EASY (winnable) -> ACE (Story Boss / Wangan King pace) */
static const ai_profile PROFILES[AI_DIFF_COUNT] = {
  /* EASY   */ {  78.0f, 21.0f, 1150.0f, 1300.0f, 8, 0.05f, 0.35f, 0.25f, 340.0f, 0.13f, 0.34f },
  /* NORMAL */ {  86.0f, 26.5f,  920.0f, 1150.0f, 5, 0.35f, 0.65f, 0.45f, 220.0f, 0.16f, 0.42f },
  /* HARD   */ {  95.0f, 32.5f,  740.0f, 1000.0f, 3, 0.65f, 0.85f, 0.65f, 120.0f, 0.19f, 0.50f },
  /* EXPERT */ { 104.0f, 38.0f,  600.0f,  880.0f, 2, 0.85f, 0.95f, 0.80f,  55.0f, 0.22f, 0.58f },
  /* ACE    */ { 116.0f, 44.0f,  480.0f,  780.0f, 1, 0.95f, 1.00f, 0.90f,  25.0f, 0.26f, 0.68f },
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

static float rand01(unsigned *rng) {
  return (float)(xorshift(rng) & 0xFFFFu) / 65535.0f;
}

void ai_reset(ai_slot *a, int seat, int difficulty, int boost_on, unsigned seed) {
  memset(a, 0, sizeof *a);
  a->seat = seat;
  a->diff = difficulty < 0 ? 0 : difficulty >= AI_DIFF_COUNT ? AI_DIFF_COUNT - 1 : difficulty;
  a->boost_on = boost_on != 0;
  a->rng = seed ^ (unsigned)(seat * 2654435761u + 0x9E3779B9u);
  /* Mix extra steps so consecutive seeds produce starkly different bot personalities */
  xorshift(&a->rng);
  xorshift(&a->rng);
  a->personality = rand01(&a->rng) * 2.0f - 1.0f; /* -1..+1 pace/cornering flair */
  /* Randomized driver archetypes every race:
   * - smoothness (0=Rough/Snappy late-braker, 1=Smooth/Silky early-apex)
   * - aggression (0=Calm/Patient wide-margin, 1=Aggressive tight-slicer & blocker)
   * Difficulty biases the baseline slightly while keeping full contrast across seats! */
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
    /* EXPERT / ACE: full smooth-vs-rough & calm-vs-aggressive contrast at high competence */
    a->smoothness = s_raw;
    a->aggression = clampf(0.35f + 0.65f * g_raw, 0.0f, 1.0f);
  }
  a->noise_phase = rand01(&a->rng) * 6.2831853f;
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
             car_input *in, float *out_sx, float *out_bias) {
  memset(in, 0, sizeof *in);
  *out_bias = 0.0f;
  const ai_profile *pr = &PROFILES[a->diff];

  float odo = road && road->valid ? road->odo : 0.0f;
  float sx = road && road->valid ? road->sx : 0.0f;
  float sx_min = road && road->valid ? road->sx_min : -4200.0f;
  float sx_max = road && road->valid ? road->sx_max : 4200.0f;
  /* Rough/aggressive bots run slightly closer to guardrails; calm/smooth bots keep extra buffer */
  float wall_m = pr->wall_margin_mm * (1.12f - 0.22f * a->aggression + 0.08f * a->smoothness);
  float lo = sx_min + wall_m;
  float hi = sx_max - wall_m;
  if (lo > hi) lo = hi = 0.5f * (sx_min + sx_max);
  float mid = 0.5f * (lo + hi);
  float half_w = 0.5f * (hi - lo);

  /* Countdown / pre-race: hold straight in current lane, rev smoothly near GO */
  if (c->race.play_state != 2 || c->race.countdown > 0.0f) {
    a->target_sx = a->desired_sx = clampf(sx, lo, hi);
    *out_sx = a->target_sx;
    in->throttle = c->race.countdown > 0.0f && c->race.countdown < 1.6f ? 0.95f : 0.0f;
    return;
  }

  /* Post-finish coast */
  if (c->race.over) {
    a->target_sx += (mid - a->target_sx) * 0.06f;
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
  if (c->impact > 6.5f) a->traffic_hits++;
  a->noise_phase += 0.022f + 0.018f * (1.0f - a->smoothness);

  /* ---- Layer 1: Story-Calibrated Cornering Speed & TRUE Inside-Apex Line ----
   * Curvature sign verified from CMcPilot: k > 0 = LEFT turn (inside apex = -sx / lo),
   * k < 0 = RIGHT turn (inside apex = +sx / hi). */
  float k_near = road && road->valid ? fabsf(road->k_near) : 0.0f;
  float k_mid = road && road->valid ? fabsf(road->k_mid) : 0.0f;
  float k_far = road && road->valid ? fabsf(road->k_far) : 0.0f;
  /* Rough/aggressive bots brake later (focus on k_near/k_mid); smooth bots anticipate k_far slightly earlier */
  float mid_w = 0.78f + 0.14f * a->smoothness;
  float far_w = k_far > 0.0080f ? (0.48f + 0.16f * a->smoothness) : 0.25f;
  float k_eff = fmaxf(k_near, fmaxf(k_mid * mid_w, k_far * far_w));

  /* Effective lateral grip: Story-NPC WMMT physics (~3.0-4.4 G) with personality variation */
  float style_grip = 1.0f + 0.05f * a->aggression + 0.03f * a->personality;
  float lat_g = pr->lat_g_max * style_grip;
  float v_corner = k_eff > 0.0006f ? sqrtf(lat_g / k_eff) : 140.0f;
  /* Only trim extreme hairpins (C1 Ginza / Hakone switchbacks, radius < 85 m) */
  if (k_eff > 0.0115f) v_corner *= 0.90f + 0.04f * a->aggression;

  /* Signed dominant curve direction -> TRUE inside apex (LEFT k>0 => -sx; RIGHT k<0 => +sx) */
  float k_signed = 0.0f;
  if (road && road->valid) {
    k_signed = fabsf(road->k_near) >= fabsf(road->k_mid) * 0.85f ? road->k_near : road->k_mid;
  }
  float apex_sx = mid;
  if (fabsf(k_signed) > 0.0014f && half_w > 400.0f) {
    float inside_dir = k_signed > 0.0f ? -1.0f : 1.0f;
    float apex_k = pr->apex_bias * (0.85f + 0.15f * a->smoothness);
    apex_sx = clampf(mid + inside_dir * half_w * apex_k, lo, hi);
  }

  /* ---- Layer 2: Native Road-Space Rival Battle Awareness (Zero Curve Error!) ---- */
  int lead_rival = -1, chase_rival = -1;
  float lead_dz = 1e9f, lead_sx = mid;
  float chase_dz = -1e9f, chase_sx = mid;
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
      chase_rival = i;
    }
    if (-rdz < worst_gap) worst_gap = -rdz;
  }
  /* Fallback to vs_gap if obs had no rivals (e.g. single-slot test) */
  for (int i = 0; i < CAR_RIVALS; ++i) {
    if (!c->race.vs_on[i]) continue;
    have_rival = 1;
    float g = -c->race.vs_gap[i];
    if (g < worst_gap) worst_gap = g;
  }

  /* Tactical preference modulated by Aggression vs Calm personality */
  float eff_draft = clampf(pr->draft_aggr * (0.70f + 0.50f * a->aggression), 0.0f, 1.0f);
  float eff_block = clampf(pr->block_aggr * (0.35f + 0.90f * a->aggression), 0.0f, 1.0f);
  float tactical_sx = apex_sx;
  float tactical_weight = 0.45f;
  int blocking = 0;

  if (a->overtake_hold > 0) a->overtake_hold--;

  if (lead_rival >= 0 && lead_dz < 55.0f) {
    float r_sx = clampf(lead_sx, lo, hi);
    if (lead_dz > 13.0f && eff_draft > 0.15f) {
      /* Slipstream directly behind rival's bumper */
      tactical_sx = r_sx;
      tactical_weight = 0.85f * eff_draft;
    } else if (lead_dz <= 13.0f) {
      /* Slingshot pass: commit to wider clear side around rival */
      if (a->overtake_hold <= 0) {
        float room_right = hi - r_sx;
        float room_left = r_sx - lo;
        a->overtake_side = room_right >= room_left ? 1 : -1;
        a->overtake_hold = 55;
      }
      tactical_sx = clampf(r_sx + (float)a->overtake_side * 2700.0f, lo, hi);
      tactical_weight = 1.25f;
    }
  } else if (chase_rival >= 0 && chase_dz > -26.0f && chase_dz < -3.0f && eff_block > 0.15f) {
    /* Defensive blocking: aggressive bots actively cover the chasing rival's passing lane */
    tactical_sx = clampf(chase_sx, lo, hi);
    tactical_weight = 1.05f * eff_block;
    blocking = 1;
  }

  /* Junction branch commitment: cleanly pick left/right branch well clear of the center splitter */
  if (c->race.jct_state == 1) {
    if (a->jct_side == 0) a->jct_side = (xorshift(&a->rng) & 1u) ? 1 : -1;
    tactical_sx = clampf(mid + (float)a->jct_side * half_w * 0.62f, lo, hi);
    tactical_weight = 2.0f;
  } else {
    a->jct_side = 0;
  }

  /* ---- Layer 3: Curve-Invariant 11-Lane Road-Space Traffic Dodger + Path-Clearance Check ---- */
  /* Immediate emergency awareness: scan closest traffic threat in our current lane first */
  float cur_lane_ttc = 99.0f;
  float margin_mm = pr->traffic_margin * (1.25f - 0.45f * a->aggression);
  const float MY_HALF_W = 940.0f;
  for (int i = 0; i < n_obs; ++i) {
    if (obs[i].kind != 0) continue;
    float dz = (obs[i].odo - odo) * 0.001f;
    if (dz < -3.0f || dz > 165.0f) continue;
    float danger_mm = MY_HALF_W + obs[i].half_w_mm + margin_mm;
    if (fabsf(sx - obs[i].sx) < danger_mm) {
      float rel_v = fmaxf(v - obs[i].speed_mps, 6.0f);
      float ttc = fmaxf(dz - obs[i].len_mm * 0.001f, 0.05f) / rel_v;
      if (ttc < cur_lane_ttc) cur_lane_ttc = ttc;
    }
  }

  /* Override reaction timer immediately whenever a traffic threat is close (< 2.4 s TTC) */
  if (cur_lane_ttc < 2.4f) a->react_timer = 0;

  float best_lane_ttc = 99.0f;
  int all_lanes_blocked = 1;
  int emergency_dodge = (cur_lane_ttc < 1.85f);

  if (--a->react_timer <= 0) {
    a->react_timer = pr->react_frames;
    float best_score = -1e9f;
    float best_sx = mid;
    const int N_LANES = 11;

    for (int li = 0; li < N_LANES; ++li) {
      float f = N_LANES > 1 ? (float)li / (float)(N_LANES - 1) : 0.5f;
      float cand_sx = lo + (hi - lo) * f;
      float score = 0.0f;
      float lane_min_ttc = 99.0f;
      int blocked = 0;

      /* Score against ALL highway traffic in exact road-space (odo, sx) */
      for (int i = 0; i < n_obs; ++i) {
        if (obs[i].kind != 0) continue;
        float dz = (obs[i].odo - odo) * 0.001f; /* meters ahead */
        if (dz < -6.0f || dz > 175.0f) continue;

        float danger_mm = MY_HALF_W + obs[i].half_w_mm + margin_mm;
        float lat_mm = fabsf(cand_sx - obs[i].sx);
        float rel_v = fmaxf(v - obs[i].speed_mps, 5.0f);
        float clear_dz = fmaxf(dz - obs[i].len_mm * 0.001f, 0.05f);
        float ttc = clear_dz / rel_v;

        /* Direct lane occupancy penalty */
        if (lat_mm < danger_mm) {
          if (dz > -4.0f && ttc < lane_min_ttc) lane_min_ttc = ttc;
          if (dz > 0.0f && dz < 25.0f) a->traffic_close++;
          float prox = 1.0f - lat_mm / danger_mm;
          if (dz <= 5.5f && dz >= -5.5f) {
            /* Side-by-side right next to a traffic car: huge repulsion */
            score -= 220.0f * (0.5f + 0.5f * prox);
            blocked = 1;
          } else if (ttc < 3.2f) {
            score -= (55.0f / (ttc + 0.14f)) * (0.45f + 0.55f * prox);
            if (ttc < 1.15f) blocked = 1;
          } else {
            score -= (10.0f / (ttc + 0.5f)) * prox;
          }
        }

        /* Path-clearance check: penalize crossing through a nearby car between cur_sx and cand_sx */
        if (dz > -3.5f && dz < 26.0f && ttc < 0.75f) {
          float seg_lo = fminf(sx, cand_sx) - (MY_HALF_W + obs[i].half_w_mm * 0.85f);
          float seg_hi = fmaxf(sx, cand_sx) + (MY_HALF_W + obs[i].half_w_mm * 0.85f);
          if (obs[i].sx > seg_lo && obs[i].sx < seg_hi && fabsf(sx - obs[i].sx) > danger_mm * 0.7f) {
            score -= 95.0f / (ttc + 0.12f);
          }
        }
      }

      /* Oncoming traffic (Hakone 2-way roads) with FIXED +sx = RIGHT projection */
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

      /* Respect side-by-side rival racers cleanly (rough/aggressive bots squeeze tighter) */
      for (int i = 0; i < n_obs; ++i) {
        if (obs[i].kind != 1 || obs[i].seat == a->seat) continue;
        float rdz = (obs[i].odo - odo) * 0.001f;
        if (rdz > -5.5f && rdz < 6.0f) {
          float r_gap = fabsf(cand_sx - obs[i].sx);
          float r_lim = 2350.0f - 350.0f * a->aggression;
          if (r_gap < r_lim) score -= 24.0f * (1.0f - r_gap / r_lim);
        }
      }

      if (!blocked) all_lanes_blocked = 0;
      if (lane_min_ttc > best_lane_ttc || best_lane_ttc == 99.0f) {
        /* track safest available lane's TTC */
      }
      if (!blocked && lane_min_ttc < best_lane_ttc) best_lane_ttc = lane_min_ttc;

      /* Tactical goal affinity (true inside apex, slipstream, slingshot, or blocking) */
      float dtact = fabsf(cand_sx - tactical_sx) * 0.001f;
      score -= dtact * 1.45f * tactical_weight;

      /* Smooth drivers prefer holding steady lanes; rough drivers snap lanes more freely */
      float dcur = fabsf(cand_sx - a->desired_sx) * 0.001f;
      float hyst = (0.20f + 0.42f * a->smoothness) * (blocking || emergency_dodge ? 0.45f : 1.0f);
      score -= dcur * hyst;

      if (score > best_score) {
        best_score = score;
        best_sx = cand_sx;
      }
    }

    /* Rough bots on lower tiers have subtle human-like wander; smooth/high-tier bots stay on rails */
    float noise_amp = pr->noise_mm * (1.25f - 0.90f * a->smoothness);
    if (!emergency_dodge && noise_amp > 5.0f) {
      best_sx = clampf(best_sx + sinf(a->noise_phase) * noise_amp, lo, hi);
    }
    a->desired_sx = best_sx;
  } else {
    all_lanes_blocked = 0;
  }

  /* Crash / jam recovery */
  if (v < 12.0f && a->ticks > 100) a->stuck_frames++;
  else a->stuck_frames = 0;
  if (a->stuck_frames > 30) a->desired_sx = mid;

  /* Dynamic lateral response: silky on clear highway, razor-fast snap when dodging traffic! */
  float base_rate = pr->lane_rate * (1.28f - 0.42f * a->smoothness);
  float rate = emergency_dodge ? pr->dodge_rate * (0.90f + 0.25f * a->aggression) : base_rate;
  if (rate > 0.85f) rate = 0.85f;
  a->target_sx += (a->desired_sx - a->target_sx) * rate;
  a->target_sx = clampf(a->target_sx, lo, hi);

  /* Emergency steer_bias assist when swerving past imminent traffic (< 1.15 s TTC) */
  float bias = 0.0f;
  if (cur_lane_ttc < 1.15f) {
    float err_m = (a->desired_sx - sx) * 0.001f;
    if (fabsf(err_m) > 0.6f) {
      bias = clampf(err_m * 0.14f, -0.38f, 0.38f); /* +bias = steer RIGHT (+sx), -bias = steer LEFT (-sx) */
    }
  }

  /* ---- Layer 4: Story-NPC Full-Throttle Drive & Battle Boost ---- */
  float target_v = pr->speed_cap_mps * (0.98f + 0.04f * a->aggression + 0.02f * a->personality);
  if (v_corner < target_v) target_v = v_corner;

  /* Authentic WMMT Battle Pacing:
   * - Trailing AI pushes harder (never lifts early, uses slipstream/catch-up urgency)
   * - EXPERT and ACE NEVER ease off when leading -> if you make a mistake, you genuinely lose! */
  if (a->boost_on && have_rival) {
    if (worst_gap < -35.0f) {
      float trail = clampf((-worst_gap - 35.0f) / 160.0f, 0.0f, 1.0f);
      float boost_k = a->diff <= AI_NORMAL ? 0.09f : a->diff == AI_HARD ? 0.08f : 0.07f;
      target_v *= 1.0f + trail * boost_k;
    } else if (a->diff <= AI_NORMAL && lead_rival < 0 && chase_rival >= 0 && chase_dz < -130.0f) {
      target_v *= 0.96f;
    }
  }

  /* Only brake for traffic if EVERY lane is truly walled off right ahead */
  if (all_lanes_blocked && cur_lane_ttc < 1.15f) {
    float safe_v = 24.0f + 22.0f * clampf(cur_lane_ttc, 0.0f, 1.0f);
    if (safe_v < target_v) target_v = safe_v;
  }

  /* Story-NPC 100% full-throttle control: hold full gas whenever at or below target_v! */
  float slip = fabsf(c->phys.slip_body);
  float dv = target_v - v;
  if (dv >= -1.2f) {
    in->throttle = 1.0f;
    /* Only feather throttle slightly on extreme tyre slide in tight corners (smooth bots feather earlier) */
    float slip_lim = 0.34f - 0.06f * a->smoothness;
    if (slip > slip_lim && k_near > 0.0075f) in->throttle = 0.78f;
    in->brake = 0.0f;
  } else if (dv > -4.5f) {
    /* Brief coast / lift on medium entry (rough bots stay on gas longer then brake sharper) */
    in->throttle = a->smoothness < 0.4f ? 0.35f : 0.15f;
    in->brake = 0.0f;
  } else {
    in->throttle = 0.0f;
    float brk_gain = 0.085f + 0.035f * (1.0f - a->smoothness);
    in->brake = clampf((-dv - 3.5f) * brk_gain, 0.0f, 0.95f);
  }

  *out_sx = a->target_sx;
  *out_bias = bias;
}

void ai_pick_car(int seat, int diff, int course, int local_match, unsigned *rng,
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

  /* Difficulty-ranged tuning (wider variance on lower difficulties, tighter & more course-optimal on higher):
   * - Local Match (local_match=1): minimum Power tune = 14 (680 HP floor, matching original Full-Tune feel!),
   *   scaling smoothly from EASY (28..30 total, 680-720 HP) up to ACE (34 total, razor-precise course meta).
   * - NPC Versus (local_match=0): full range from EASY (6..12, ~400-520 HP) to ACE (34, 820 HP) so stock garage cars can race EASY. */
  int city = car_course_city(course);
  int ideal_pw = 17; /* balanced default (C1 / Tokyo) */
  if (city == CAR_HAKONE) ideal_pw = 15;
  else if (course == 4 || course == 5) ideal_pw = 22; /* Wangan / Yokohane 820 HP */
  else if (city == CAR_OSAKA || city == CAR_NAGOYA) ideal_pw = 19;

  int tot_min, tot_max, jitter;
  float course_weight;
  if (local_match) {
    if (diff <= AI_EASY)        { tot_min = 28; tot_max = 30; jitter = 2; course_weight = 0.0f; }
    else if (diff == AI_NORMAL) { tot_min = 29; tot_max = 32; jitter = 2; course_weight = 0.25f; }
    else if (diff == AI_HARD)   { tot_min = 31; tot_max = 33; jitter = 2; course_weight = 0.55f; }
    else if (diff == AI_EXPERT) { tot_min = 32; tot_max = 34; jitter = 1; course_weight = 0.85f; }
    else                        { tot_min = 34; tot_max = 34; jitter = 1; course_weight = 1.00f; }
  } else {
    if (diff <= AI_EASY)        { tot_min =  6; tot_max = 12; jitter = 3; course_weight = 0.0f; }
    else if (diff == AI_NORMAL) { tot_min = 16; tot_max = 22; jitter = 2; course_weight = 0.25f; }
    else if (diff == AI_HARD)   { tot_min = 24; tot_max = 30; jitter = 2; course_weight = 0.55f; }
    else if (diff == AI_EXPERT) { tot_min = 31; tot_max = 34; jitter = 1; course_weight = 0.85f; }
    else                        { tot_min = 34; tot_max = 34; jitter = 1; course_weight = 1.00f; }
  }

  int total = tot_min + (tot_max > tot_min ? (int)(xorshift(rng) % (unsigned)(tot_max - tot_min + 1)) : 0);
  /* Target power fraction blended between 50/50 and course-optimal ratio */
  float ideal_frac = (float)ideal_pw / 34.0f;
  float frac = 0.5f + (ideal_frac - 0.5f) * course_weight;
  int j = jitter > 0 ? (int)(xorshift(rng) % (unsigned)(2 * jitter + 1)) - jitter : 0;
  if (diff == AI_ACE && (seat & 1) == 0) j = 0; /* ACE cars stay razor-close to meta */
  int pw = (int)floorf((float)total * frac + 0.5f) + j;
  int min_pw = local_match ? 14 : (total >= 20 ? 10 : 0);
  int min_hd = local_match ? 10 : (total >= 20 ? 10 : 0);
  int max_pw = total > CAR_TUNE_MAX ? CAR_TUNE_MAX : total;
  if (total - max_pw < min_hd) max_pw = total - min_hd;
  if (max_pw < min_pw) max_pw = min_pw;
  if (pw < min_pw) pw = min_pw;
  if (pw > max_pw) pw = max_pw;
  int hd = total - pw;
  if (hd > CAR_TUNE_MAX) hd = CAR_TUNE_MAX, pw = total - hd;
  if (hd < 0) hd = 0;

  *out_maker = mk;
  *out_car = ci;
  *out_color = col;
  *out_power = pw;
  *out_handling = hd;
}
