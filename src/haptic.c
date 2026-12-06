#include "haptic.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* What the arcade's CCamEff (car_state.camfx[0], the shake's strength) did on the road in a test drive: an expansion joint raised it from nothing to
 * about 0.2 (0.22 at 120 km/h, 0.23 at 150), twice 5 frames apart (the front axle, then the rear), every 41 m; a wall hit or a scrape to 0.8-2
 * (the sparks, the change of velocity beside it). So a rise with sparks or a hit is a wall, a rise without is the road. */
typedef struct {
  float prev_amp;
  float wall, joint; /* the pulses' envelopes, 0..1 */
  float scrape;      /* a wall's scrape, smoothed */
  float slip;        /* the slip angle's rumble, smoothed */
  float c[3][2];     /* the three effects (wall, joint, slip), each its heavy and light motor */
} haptic_chan;

static int H_PCT[4] = { 8, 10, 10, 5 };
static haptic_chan H[4];

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void haptic_set_levels(const int pct[4]) {
  for (int i = 0; i < 4; ++i) H_PCT[i] = pct[i] < 0 ? 0 : pct[i] > 10 ? 10 : pct[i];
}

void haptic_reset_p(int p) {
  if (p < 0 || p >= 4) return;
  haptic_chan *h = &H[p];
  h->prev_amp = h->wall = h->joint = h->scrape = h->slip = 0.0f;
  for (int i = 0; i < 3; ++i) h->c[i][0] = h->c[i][1] = 0.0f;
}

void haptic_reset_all(void) {
  for (int p = 0; p < 4; ++p) haptic_reset_p(p);
}

void haptic_reset(void) { haptic_reset_all(); }

void haptic_step_p(int p, const car_state *c, int running) {
  if (p < 0 || p >= 4) return;
  if (!running) {
    haptic_reset_p(p);
    return;
  }
  haptic_chan *h = &H[p];
  const float amp = c->camfx[0];
  const int rise = amp > h->prev_amp * 1.08f + 0.02f;
  const int wall = c->effect.spark > 0.0f || c->impact > 0.0f;
  h->prev_amp = amp;
  const float kmh = fabsf(c->speed) * 3.6f;
  if (rise) {
    if (wall) { /* a hit: the camera's shake is 0.8 and up, the change of velocity (impact) 7 and up */
      float a = clampf(0.35f + 0.25f * amp + c->impact / 60.0f, 0.35f, 1.0f);
      if (a > h->wall) h->wall = a;
    } else { /* a joint (the zebra, the guard rail's strip): the faster, the harder, but only a tap */
      float a = clampf(0.12f + 1.5f * amp, 0.15f, 0.55f);
      if (a > h->joint) h->joint = a;
    }
  }
  h->wall *= 0.88f;  /* about 0.15 s to a tenth */
  h->joint *= 0.70f; /* about 0.06 s */
  /* the scrape along a wall: a buzz while the arcade's sparks are thrown, more with the speed */
  float scrape = c->effect.spark > 0.0f ? 0.25f + 0.35f * clampf(kmh / 150.0f, 0.0f, 1.0f) : 0.0f;
  h->scrape += (scrape - h->scrape) * 0.3f;
  /* the constant one: the body's slip angle (the angle between where the car points and where it goes; 0.06 rad is 3.5 degrees of a car that
   * holds the road, 0.45 a drift) on the heavy motor, only at speed (a car turning on the spot has no slip to feel) */
  float sa = fabsf(c->phys.slip_body);
  float s = clampf((sa - 0.06f) / (0.45f - 0.06f), 0.0f, 1.0f);
  s = s * s * (3.0f - 2.0f * s);
  float g = clampf((fabsf(c->speed) - 6.0f) / 8.0f, 0.0f, 1.0f);
  h->slip += (s * g - h->slip) * 0.2f;

  /* each effect's two motors, before the strengths (they apply in haptic_get, so a change in the menu is felt at once) */
  h->c[0][0] = fmaxf(h->wall, h->scrape), h->c[0][1] = fmaxf(h->wall * 0.7f, h->scrape * 0.6f);
  h->c[1][0] = h->joint * 0.35f, h->c[1][1] = h->joint;
  h->c[2][0] = 0.6f * h->slip, h->c[2][1] = 0.18f * h->slip;
  if (p == 0 && getenv("MT3DX_FXLOG") && (h->wall > 0.01f || h->joint > 0.01f || h->scrape > 0.01f || h->slip > 0.01f)) {
    static unsigned n;
    fprintf(stderr, "rumble %u: wall %.2f joint %.2f scrape %.2f slip %.2f (%.0f km/h, slip angle %.3f)\n", ++n, (double)h->wall, (double)h->joint,
            (double)h->scrape, (double)h->slip, (double)kmh, (double)c->phys.slip_body);
  }
}

void haptic_step(const car_state *c, int running) { haptic_step_p(0, c, running); }

void haptic_get_p(int p, float *low, float *high) {
  if (p < 0 || p >= 4) {
    *low = *high = 0.0f;
    return;
  }
  const haptic_chan *h = &H[p];
  const float overall = (float)H_PCT[0] / 10.0f;
  float lo = 0.0f, hi = 0.0f;
  for (int i = 0; i < 3; ++i) {
    const float k = (float)H_PCT[1 + i] / 10.0f; /* the wall's, the joints', the slip's */
    if (i < 2) { /* a hit and a tap on top of one another: the stronger */
      lo = fmaxf(lo, h->c[i][0] * k), hi = fmaxf(hi, h->c[i][1] * k);
    } else { /* the slip's constant rumble is added to what is going on */
      lo += h->c[i][0] * k, hi += h->c[i][1] * k;
    }
  }
  *low = clampf(lo * overall, 0.0f, 1.0f);
  if (*low < 0.03f) *low = 0.0f; /* (the envelopes only fall towards 0: a hair of a rumble would drive a pad's motor at its least for ever) */
  *high = clampf(hi * overall, 0.0f, 1.0f);
  if (*high < 0.03f) *high = 0.0f;
}

void haptic_get(float *low, float *high) { haptic_get_p(0, low, high); }
