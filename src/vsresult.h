/* ---- the page after a local race (included by menu.c after vslist.h; not in Lite). vs.match has the cars by their places: the winner large on the left, the
 * others in lanes under each other, in a team battle the teams under the winner. The places are big_result()'s (biglobby.h). Frames, at 60 a second: the winner's lane shuts over the
 * race and draws back to its place, its car drives in and stops, 1ST lands and the time counts up, the others follow one by one with their distances. ---- */
#define RES_SHUT 12     /* the winner's lane covers the screen */
#define RES_BACK 24     /* and takes this long back to its place */
#define RES_CAR 14      /* the winner's car starts */
#define RES_NAME 44     /* its words */
#define RES_NEXT 30     /* the second car, then one every RES_STEP */
#define RES_STEP 4
#define RES_TEAMS 58

static int res_from(int k) { return RES_NEXT + RES_STEP * (k - 1); }
static int res_frame(const menu_standing *r, int k) { return (r->t - (k ? res_from(k) : RES_CAR)) * 3 / 2; } /* (a car's way in, faster than before a race) */
static float res_words(const menu_standing *r, int k) { return vsl_ease((float)(res_frame(r, k) - VSL_NAME) / 12.0f); }
int menu_standing_in(const menu_standing *r) { /* everything stands */
  const int last = res_from(r->n - 1) + VSL_STOP * 2 / 3 + 14;
  return last > MENU_STANDING_STAMP + 50 ? last : MENU_STANDING_STAMP + 50;
}
int menu_standing_stay(const menu_standing *r) { return menu_standing_in(r) + 330; }

static void res_place(int p, char *t, size_t n) { snprintf(t, n, "%d%s", p, p == 1 ? "ST" : p == 2 ? "ND" : p == 3 ? "RD" : "TH"); }
static void res_who(const menu_state *m, const menu_standing *r, int k, char *t, size_t n) {
  if (k == m->vs.match_me) snprintf(t, n, "YOU");
  else snprintf(t, n, m->vs.match[k].cpu ? "CPU %d" : "%dP", r->seat[k] + 1);
}
/* the winner's time, the others' distance; k: how much of it has been counted up */
static void res_gap(const menu_standing *r, int i, float k, char *t, size_t n) {
  const int ms = (int)(r->time * 1000.0f * k);
  if (!i) snprintf(t, n, "%d'%02d\"%03d", ms / 60000, ms / 1000 % 60, ms % 1000);
  else snprintf(t, n, "+%d M", (int)(r->gap[i] * k + 0.5f));
}
/* words with their middle at y; align 0 from x on, 1 around it, 2 up to it (1024 x 768) */
static void res_text(const char *t, float x, float y, float px, int align, unsigned rgb, float a) {
  if (a > 0) hud_ui_text(t, x - 0.5f * (float)align * hud_ui_text_width(t, px), y - 3.5f * px, px, VSL_RGB(rgb), a);
}

int menu_standing_scene3d(const menu_state *m, const menu_standing *r, menu_scene *s) {
  memset(s, 0, sizeof *s);
  vsl_eye(s);
  for (int k = 0; k < r->n; ++k) {
    const big_place p = big_result(r->n, k, r->teams, vsl_narrow());
    const int f = res_frame(r, k), stood = r->t - RES_CAR - VSL_STOP * 2 / 3;
    if (f >= 0) vsl_car(m, k, &p, (float)f, k || stood < 0 ? 0.0f : 10.0f * DEG * vsl_ease((float)stood / 60.0f) * sinf((float)stood / 55.0f), s); /* (the winner's sways a little) */
  }
  return s->n > 0;
}

void menu_standing_draw(const menu_state *m, const menu_standing *r, float screen_w, float screen_h, void (*draw3d)(void *), void *ctx) {
  const int n = r->n, teams = r->teams, narrow = vsl_narrow();
  const float edge = anm_edge(), side = edge / 1.6f;
  const big_place w = big_result(n, 0, teams, narrow);
  char t[64];
#define RES_EACH(k) for (int k = 1; k < n; ++k) if (vsl_has(m, k))
  if (r->t >= RES_SHUT && ID.shogo_bg >= 0) anm_draw(ID.shogo_bg, 0, 1);
  if (teams) hud_ui_begin(screen_w, screen_h);
  RES_EACH(k) {
    const big_place p = big_result(n, k, teams, narrow);
    if (r->t >= RES_SHUT) vsl_lane(m, k, &p, (float)res_frame(r, k));
  }
  const float shut = vsl_ease((float)(r->t + 1) / RES_SHUT), back = vsl_ease((float)(r->t - RES_SHUT) / RES_BACK), far = 640.0f + side + 100.0f, left = -side - 100.0f;
  const float y = 1.5f + back * w.y, h = 480.0f + back * (w.h - 3.0f - 480.0f), lean = vsl_lean(h);
  const float end = r->t < RES_SHUT ? left + (far - left) * shut : far + (w.end - far) * back;
  if (vsl_has(m, 0)) vsl_strip(m, 0, left, end, y, h, lean);
  if (teams) hud_ui_end();
  const int glint = (r->t - RES_SHUT - RES_BACK) % 210; /* a light runs over the winner's lane, now and then again */
  if (r->t > RES_SHUT + RES_BACK && glint < 44) {
    const float at = left + (w.end + 60.0f - left) * (float)glint / 44.0f, x0 = fminf(at - 46.0f, w.end), x1 = fminf(at, w.end), o = 0.5f * lean, z = 1.6f;
    hud_ui_begin(screen_w, screen_h);
    hud_ui_tri(z * (x0 + o), z * y, z * (x1 + o), z * y, z * (x0 - o), z * (y + h), 1, 1, 1, 0.20f);
    hud_ui_tri(z * (x1 + o), z * y, z * (x1 - o), z * (y + h), z * (x0 - o), z * (y + h), 1, 1, 1, 0.20f);
    hud_ui_end();
  }
  if (draw3d && r->t >= RES_SHUT) draw3d(ctx);

  /* the logos */
  const float name = vsl_ease((float)(r->t - RES_NAME) / 12.0f), slide = 40.0f * (1.0f - name);
  const float logo_y = teams ? 292.0f : 330.0f, logo = teams ? 1.1f : 1.5f;
  if (vsl_has(m, 0)) vsl_logo(m, 0, 112.0f - slide, logo_y, logo, 200, name, 0);
  for (int hud = 0; hud < 2; ++hud) {
    if (hud) hud_ui_begin(screen_w, screen_h);
    RES_EACH(k) {
      const big_place p = big_result(n, k, teams, narrow);
      const float a = res_words(r, k), dx = 24.0f * (1.0f - a);
      if (a > 0) vsl_logo(m, k, (p.words == BIG_TWO ? 520.0f : 522.0f) + dx, p.y + (p.words == BIG_TWO ? 0.70f : 0.5f) * p.h, p.words == BIG_TWO ? fminf(p.h / 74.0f, 1.35f) : 0.92f, p.words == BIG_TWO ? 200.0f : 116.0f, a, hud);
    }
  }
  if (vsl_has(m, 0)) vsl_logo(m, 0, 112.0f - slide, logo_y, logo, 200, name, 1);

  /* the bar at the top */
  const float drop = -70.0f * (1.0f - vsl_ease((float)(r->t - RES_SHUT) / 14.0f));
  hud_ui_rect(-edge, drop, 1024.0f + 2.0f * edge, 66, 0.04f, 0.04f, 0.05f, 0.95f);
  hud_ui_rect(-edge, drop + 64, 1024.0f + 2.0f * edge, 3, 1.0f, 0.42f, 0.05f, 1);
  if (teams) snprintf(t, sizeof t, "%s TEAM WINS", BIG_TEAM_NAME[r->order[0]]);
  res_text(teams ? t : "RESULT", 24, drop + 33, 4.4f, 0, teams ? BIG_TEAM_RGB[r->order[0]] : 0xFFFFFF, 1);
  snprintf(t, sizeof t, "%s   %d KM", menu_vs_ramp_name(m->vs.ramp), m->vs.km);
  res_text(t, 1000, drop + 33, fit_px(t, 2.8f, 560), 2, 0xFF8C26, 1);

  /* the others' words */
  for (int k = 1; k < n; ++k) {
    const big_place p = big_result(n, k, teams, narrow);
    const int two = p.words == BIG_TWO;
    const float a = res_words(r, k), dx = 40.0f * (1.0f - a), mid = 1.6f * (p.y + 0.5f * p.h), y1 = two ? mid - 0.33f * p.h : mid, px = two ? fminf(p.h / 19.0f, 4.4f) : 2.9f;
    if (a <= 0) continue;
    if (k == m->vs.match_me) hud_ui_rect(1024 + edge - 10, 1.6f * (p.y + 1.5f), 10, 1.6f * (p.h - 3), 1.0f, 0.5f, 0.1f, a * (0.75f + 0.25f * sinf((float)r->t / 9.0f)));
    res_place(k + 1, t, sizeof t);
    res_text(t, 1.6f * p.text + dx, y1, px * 1.12f, 0, 0xFFFFFF, a);
    res_who(m, r, k, t, sizeof t);
    res_text(t, (two ? 760.0f : 684.0f) + dx, y1, fit_px(t, px, two ? 130 : 76), 0, 0xFFFFFF, a);
    res_gap(r, k, vsl_ease((float)(res_frame(r, k) - VSL_NAME) / 32.0f), t, sizeof t);
    res_text(t, 1010 + dx, y1, fit_px(t, px, 92), 2, 0xFFFFFF, a);
  }

  /* the winner's */
  const float land = vsl_ease((float)(r->t - MENU_STANDING_STAMP + 7) / 8.0f), big = 7.6f * (2.6f - 1.6f * land); /* 1ST comes down on the page */
  const float x0 = 26.0f - 0.5f * edge;
  res_text("1ST", x0 + 0.5f * hud_ui_text_width("1ST", 7.6f), 112, big, 1, 0xB07A00, land);
  const float count = vsl_ease((float)(r->t - MENU_STANDING_STAMP) / 36.0f);
  const unsigned gold = r->t < MENU_STANDING_STAMP + 36 || r->t > MENU_STANDING_STAMP + 44 ? 0xFFD84A : 0xFFFFFF; /* (a flash as it stops) */
  res_who(m, r, 0, t, sizeof t);
  if (!teams) {
    res_text(t, 180 - 1.6f * slide, 440, 6.0f, 1, 0xFFFFFF, name);
    res_gap(r, 0, count, t, sizeof t);
    res_text(t, 180 - 1.6f * slide, 620, 5.4f, 1, gold, name);
  } else {
    res_text(t, 24 - 0.5f * edge - 1.6f * slide, 416, 4.4f, 0, 0xFFFFFF, name);
    res_gap(r, 0, count, t, sizeof t);
    res_text(t, 338 - 1.6f * slide, 416, 3.7f, 2, gold, name);
    const float th = fminf(230.0f / (float)teams, 58), left_x = 14 - 0.8f * edge, tw = 410 - left_x;
    for (int i = 0; i < teams; ++i) { /* the teams, as they stand */
      const float a = vsl_ease((float)(r->t - RES_TEAMS - 6 * i) / 16.0f), x = left_x - (tw + 2.0f * edge) * (1.0f - a), top = 506 + th * (float)i, px = fminf(th / 15.0f, 3.4f);
      const int team = r->order[i];
      if (a <= 0) break;
      hud_ui_rect(x, top, tw, th - 4, VSL_RGB(BIG_TEAM_DARK[team]), 1), hud_ui_rect(x, top, 8, th - 4, VSL_RGB(BIG_TEAM_RGB[team]), 1);
      snprintf(t, sizeof t, "%d  %c  %s", i + 1, 'A' + team - 1, BIG_TEAM_NAME[team]);
      res_text(t, x + 22, top + 0.5f * th - 2, px, 0, 0xFFFFFF, 1);
      if (r->first_car) res_place(r->score[team], t, sizeof t);
      else snprintf(t, sizeof t, "%d PT", (int)((float)r->score[team] * vsl_ease((float)(r->t - RES_TEAMS - 6 * i - 10) / 30.0f) + 0.5f));
      res_text(t, x + tw - 12, top + 0.5f * th - 2, px, 2, 0xFFFFFF, 1);
    }
  }
  hud_ui_end();
#undef RES_EACH
}
int menu_standing_covers(const menu_standing *r) { return r->t > RES_SHUT; } /* nothing of the race shows */
