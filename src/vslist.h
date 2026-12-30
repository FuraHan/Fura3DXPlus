/* ---- the cars of a local race coming in (included by menu.c; not in Lite), in place of the arcade's screen (MENU_VS_MATCH), which has places for four.
 * Each car drives in as on that one (BATTLE), a lane in its paint behind it; in a team battle (vs.match_teams, from 4 cars on) the lanes are in the
 * teams' colours, each team's cars together. The places are big_cell()'s (biglobby.h), 640 x 480. The page after the race (vsresult.h) draws its cars
 * and lanes with these too. ---- */
#define VSL_FIRST 10  /* the first car starts, then one every VSL_NEXT frames */
#define VSL_NEXT 5
#define VSL_TURN 46   /* of its way in: it turns to the viewer, and its lane goes on under it to its end */
#define VSL_NAME 52   /* the lane is past the words: they show */
#define VSL_STOP 66   /* it stands */
#define VSL_READ 70   /* frames from VS to the end */
#define VSL_UNIT 0.554f /* a small car's unit at size 1 (menu_car.cp), in points */

static int vsl_on(const menu_state *m) { return m->vs.match_lanes; }
static int vsl_narrow(void) { return anm_edge() < 60.0f; }
/* car i's cell, and when it comes in */
static int vsl_cell(const menu_state *m, int i) {
  unsigned char team[MENU_MATCH_CARS];
  if (!m->vs.match_teams) return i;
  for (int k = 0; k < MENU_MATCH_CARS; ++k) team[k] = m->vs.match[k].team;
  return big_team_cell(m->vs.match_n, m->vs.match_teams, team, i);
}
static big_place vsl_place(const menu_state *m, int i) { return big_cell(m->vs.match_n, vsl_cell(m, i), m->vs.match_teams, vsl_narrow()); }
static int vsl_from(int cell) { return VSL_FIRST + VSL_NEXT * cell; }
static int vsl_vs(const menu_state *m) { return vsl_from(m->vs.match_n - 1) + VSL_STOP; }
static int vsl_end(const menu_state *m) { return vsl_vs(m) + VSL_READ; }
static float vsl_ease(float t) { return t <= 0 ? 0.0f : t >= 1 ? 1.0f : t * t * (3 - 2 * t); }
static const battle_frame *vsl_frame(int f) { return &BATTLE[f < 0 ? 0 : f >= BATTLE_FRAMES ? BATTLE_FRAMES - 1 : f]; }
/* the scene's time with its part of a frame (match_sub), and value k of the body's matrix at such a time */
static float vsl_now(const menu_state *m) { return (float)m->vs.match_t + m->vs.match_sub; }
static float vsl_body(float f, int k) {
  const int i = (int)floorf(f);
  const float a = vsl_frame(i)->body[k];
  return a + (vsl_frame(i + 1)->body[k] - a) * (f - (float)i);
}
/* cars come in or the VS lands: the course's loading keeps off (39: match_overlay_frame's landing) */
static int vsl_moves(const menu_state *m) { return m->vs.match_t <= vsl_vs(m) + 39; }
static int vsl_has(const menu_state *m, int i) { /* (a car this build knows) */
  const int mk = m->vs.match[i].maker, cr = m->vs.match[i].car;
  return mk >= 0 && mk < CARDB_ALL && cr >= 0 && cr < CARDB_NCARS[mk];
}
#define VSL_RGB(c) (float)((c) >> 16) / 255.0f, (float)((c) >> 8 & 255) / 255.0f, (float)((c) & 255) / 255.0f

/* what the car's distance from the camera (1000 off) makes of its way on frame f: further back at the start, smaller */
static float vsl_depth(const big_place *p, float f) { return 1000.0f / (1000.0f - p->size * (vsl_body(f, 14) - vsl_frame(BATTLE_FRAMES)->body[14])); }
/* what the way in is stretched by, for the car to start outside a wide screen too */
static float vsl_stretch(const big_place *p) {
  const float edge = anm_edge() / 1.6f, out = (p->right ? 640.0f + edge - p->car : p->car + edge) / (p->size * VSL_UNIT * vsl_depth(p, 0)) + 31.0f; /* (31: half a car, and a bit) */
  return fmaxf(out / (BATTLE[0].body[12] - vsl_frame(BATTLE_FRAMES)->body[12]), 1.0f);
}
/* how far the car still is from its place on its frame f, in points */
static float vsl_away(const big_place *p, float f) {
  return (vsl_body(f, 12) - vsl_frame(BATTLE_FRAMES)->body[12]) * vsl_stretch(p) * p->size * VSL_UNIT * vsl_depth(p, f);
}

static void vsl_eye(menu_scene *s) {
  s->env = 0;
  s->fov_x = 73.0f * DEG;
  s->eye[1] = 10.0f, s->eye[2] = 50.0f, s->at[1] = 3.0f;
}
/* car i at its place on frame f of its way in, turned by yaw where it stands */
static void vsl_car(const menu_state *m, int i, const big_place *p, float f, float yaw, menu_scene *s) {
  if (s->n >= MENU_MAX_CARS) return;
  const battle_frame *bf = vsl_frame((int)floorf(f)), *end = vsl_frame(BATTLE_FRAMES);
  menu_car *c = &s->cars[s->n++];
  match_car(m, i, c);
  c->cp = p->size > 7.0f ? 2 : 1;
  c->cp_x = p->car, c->cp_y = p->cy;
  float b[16];
  for (int e = 0; e < 16; ++e) b[e] = vsl_body(f, e);
  b[12] = (b[12] - end->body[12]) * vsl_stretch(p), b[13] -= end->body[13], b[14] -= end->body[14];
  for (int e = 0; e < 16 && !p->right; ++e) /* (from the left: mirrored, as match_car_matrix) */
    if ((e / 4 == 0) != (e % 4 == 0)) b[e] = -b[e];
  const float turn[16] = { cosf(yaw), 0, -sinf(yaw), 0, 0, 1, 0, 0, sinf(yaw), 0, cosf(yaw), 0, 0, 0, 0, 1 };
  match_mul(b, turn, b);
  const float z = p->size, a = (p->size > 7.0f ? 11.0f : 13.0f) * DEG, cs = z * cosf(a), sn = z * sinf(a);
  const float seen[16] = { z, 0, 0, 0, 0, cs, sn, 0, 0, -sn, cs, 0, 0, 0, 0, 1 }; /* (its size, and a little from above) */
  match_mul(c->model, b, seen);
  c->driver = 1;
  match_wheels(c, bf, !p->right);
}

static int vsl_scene3d(const menu_state *m, menu_scene *s) {
  vsl_eye(s);
  for (int i = 0; i < m->vs.match_n; ++i) {
    const big_place p = vsl_place(m, i);
    vsl_car(m, i, &p, vsl_now(m) - (float)vsl_from(vsl_cell(m, i)), 0, s);
  }
  return 1;
}

static void vsl_step(menu_state *m) {
  const int hold = m->vs.match_wait && m->vs.match_t >= vsl_end(m); /* (the course is not in yet) */
  if (hold) return;
  const int f = ++m->vs.match_t;
  if (f == vsl_vs(m) + 1) snd_menu(SND_CUTIN2);
  match_engine(m, f + MATCH_CARS - VSL_FIRST);
}

/* a slanted strip from x0 to x1 in car i's paint, or in its team's colour (between hud_ui_begin and hud_ui_end then), with a bright upper edge */
static void vsl_strip(const menu_state *m, int i, float x0, float x1, float y, float h, float lean) {
  const int mk = m->vs.match[i].maker, cr = m->vs.match[i].car, co = m->vs.match[i].color, team = m->vs.match[i].team;
  const cardb_car *c = &CARDB_CARS[mk][cr];
  int paint = anm_sprite(color_of(mk, cr, co >= 0 && co < c->ncolors ? co : 0, m->vs.match[i].ccolor)->swatch);
  if (paint < 0) paint = anm_sprite(CARDB_CARS[0][0].colors[0].swatch); /* (a paint without its chip in this build) */
  static const float CHIP[2][4] = { { 40, 19, 88, 21 }, { 40, 31, 88, 43 } }, SHADE[2][4] = { { 1, 1, 1, 1 }, { 0.55f, 0.55f, 0.55f, 1 } }, CUT[3] = { 0, 0.12f, 1 }; /* (its bright upper edge; its face, dark enough for white words) */
  for (int k = 0; k < 2; ++k) {
    const float to[4] = { x0, y + CUT[k] * h, x1, y + CUT[k + 1] * h }, off[2] = { lean * (0.5f - CUT[k]), lean * (0.5f - CUT[k + 1]) }, z = 1.6f;
    if (!team) {
      anm_draw_part_lean(paint, CHIP[k], to, off, SHADE[k]);
      continue;
    }
    const unsigned rgb = (k ? BIG_TEAM_DARK : BIG_TEAM_RGB)[team];
    hud_ui_tri(z * (to[0] + off[0]), z * to[1], z * (to[2] + off[0]), z * to[1], z * (to[0] + off[1]), z * to[3], VSL_RGB(rgb), 1);
    hud_ui_tri(z * (to[2] + off[0]), z * to[1], z * (to[2] + off[1]), z * to[3], z * (to[0] + off[1]), z * to[3], VSL_RGB(rgb), 1);
  }
}
static float vsl_lean(float h) { return fminf(0.45f * h, 92.0f); }

/* car i's lane on frame f of its way in: from its side of the screen to just behind the car, and on to its slanted end as the car turns and stops */
static void vsl_lane(const menu_state *m, int i, const big_place *p, float f) {
  if (f < 0) return;
  const float side = p->right ? 1.0f : -1.0f, h = p->h - 3.0f, lean = vsl_lean(h);
  const float in = fabsf(p->car - p->end), at = p->car + side * (vsl_away(p, f) + 10.0f - (in + 10.0f) * vsl_ease((f - VSL_TURN) / 26.0f));
  const float far = p->right ? 640.0f + anm_edge() / 1.6f + lean : -anm_edge() / 1.6f - lean;
  if ((far - at) * side > 0) vsl_strip(m, i, fminf(at, far), fmaxf(at, far), p->y + 1.5f, h, lean);
}

/* car i's logo, its middle at x, y; hud 1 (between hud_ui_begin and hud_ui_end) the name of a car without one, at most w wide */
static void vsl_logo(const menu_state *m, int i, float x, float y, float size, float w, float a, int hud) {
  const int mk = m->vs.match[i].maker, cr = m->vs.match[i].car, logo = anm_sprite(cardb_plate(&CARDB_CARS[mk][cr], m->vs.match[i].color));
  if (hud && logo < 0) {
    char t[96];
    menu_car_name(mk, cr, m->vs.match[i].color, t, sizeof t);
    const float px = fit_px(t, 2.6f * size, w * 1.6f);
    hud_ui_text(t, x * 1.6f - 0.5f * hud_ui_text_width(t, px), y * 1.6f - 3.5f * px, px, 1, 1, 1, a);
  }
  const float at[6] = { x - 64.0f * size, y - 16.0f * size, size, 0, 0, size };
  if (!hud && logo >= 0) anm_draw_sprite_xf(logo, at, a);
}

/* the words on car i's lane: hud 1 who it is (and the name of a car without its logo), 0 the logo and the power in the plate's own digits */
static void vsl_words(const menu_state *m, int i, const big_place *p, int hud) {
  const int mk = m->vs.match[i].maker, cr = m->vs.match[i].car, st = p->words;
  const float a = vsl_ease((vsl_now(m) - (float)(vsl_from(vsl_cell(m, i)) + VSL_NAME)) / 9.0f), mid = p->y + 0.5f * p->h;
  if (a <= 0) return;
  const float k = st == BIG_BELOW ? (p->h > 300 ? 1.7f : 1.15f) : st == BIG_LINE ? 0.8f : p->text_w < 200 ? 0.86f : fminf(p->h / 92.0f, 1.75f); /* (their size) */
  const float y1 = st == BIG_BELOW ? p->y + (p->h > 300 ? 0.72f : 0.70f) * p->h : st == BIG_LINE ? mid + 1 : mid - 0.19f * p->h, y2 = st == BIG_BELOW ? p->y + (p->h > 300 ? 0.86f : 0.875f) * p->h : st == BIG_LINE ? mid + 1 : mid + 0.21f * p->h;
  const float big = st == BIG_LINE ? fminf(1.0f, p->h / 34.0f) : fminf(1.25f * k, p->h / 60.0f);
  char t[96];
  vsl_logo(m, i, p->text + 0.5f * p->text_w, y2, big, st == BIG_LINE ? 120.0f : p->text_w, a, hud);
  if (hud) {
    int at = 0;
    if (m->vs.match[i].team) at = snprintf(t, sizeof t, "%c  ", 'A' + m->vs.match[i].team - 1);
    if (i == m->vs.match_me) snprintf(t + at, sizeof t - (size_t)at, "YOU");
    else snprintf(t + at, sizeof t - (size_t)at, m->vs.match[i].cpu ? "CPU %d" : "%dP", i + 1);
    hud_ui_text(t, p->text * 1.6f, y1 * 1.6f - 3.5f * 4.2f * k, 4.2f * k, 1, 1, 1, a);
    return;
  }
  const float s = 1.45f * k;
  int plate[5] = { -1, -1, -1, -1, -1 };
  const int r35 = match_r35(mk, cr), word = anm_sprites(ID.plate, plate, 5) > 4 ? plate[4] : -1; /* (the plate's "HP") */
  if (r35) snprintf(t, sizeof t, "%d-%d", m->vs.match[i].power, m->vs.match[i].handling);
  else snprintf(t, sizeof t, "%d", car_tune_hp(CARDB_CARS[mk][cr].hp, m->vs.match[i].power));
  float x = p->text + p->text_w - (r35 ? 0.0f : 20.0f * s) - 8.0f * s * (float)strlen(t) - 2.0f;
  for (const char *q = t; *q; ++q, x += 8.0f * s) {
    const float d[6] = { x, y1 - 7.5f * s, s, 0, 0, s };
    anm_draw_sprite_xf(anm_sprite(CARD_GLYPH2 + (*q == '-' ? 10 : *q - '0')), d, a);
  }
  const float d[6] = { p->text + p->text_w - 24.0f * s, y1 - 4.5f * s, s, 0, 0, s };
  if (!r35 && word >= 0) anm_draw_sprite_xf(word, d, a);
}

static void vsl_draw(const menu_state *m, int clock, float screen_w, float screen_h, void (*draw3d)(void *), void *ctx) {
  const int n = m->vs.match_n, f = m->vs.match_t, end = vsl_end(m);
  const float fade = f < MATCH_FADE ? (float)(f + 1) / MATCH_FADE : f > end ? fmaxf(1.0f - (float)(f - end) / MATCH_FADE, 0) : 1.0f, edge = anm_edge();
  char t[64];
  anm_fill(0, 0, 0, 1);
  if (ID.shogo_bg >= 0) anm_draw(ID.shogo_bg, 0, 1);
#define VSL_EACH(i) for (int i = 0; i < n; ++i) if (vsl_has(m, i))
  if (m->vs.match_teams) hud_ui_begin(screen_w, screen_h);
  VSL_EACH(i) {
    const big_place p = vsl_place(m, i);
    vsl_lane(m, i, &p, vsl_now(m) - (float)vsl_from(vsl_cell(m, i)));
  }
  if (m->vs.match_teams) hud_ui_end();
  if (draw3d) draw3d(ctx);
  hud_ui_begin(screen_w, screen_h);
  hud_ui_rect(-edge, 0, 1024.0f + 2.0f * edge, 66, 0.04f, 0.04f, 0.05f, 0.92f);
  hud_ui_rect(-edge, 64, 1024.0f + 2.0f * edge, 3, 1.0f, 0.42f, 0.05f, 1);
  const char *start = menu_vs_ramp_name(m->vs.ramp);
  hud_ui_text(start, 24, 20, fit_px(start, 3.4f, 640), 1, 1, 1, 1);
  if (m->vs.match_teams) snprintf(t, sizeof t, "%d KM   %d CARS   %d TEAMS", m->vs.km, n, m->vs.match_teams);
  else snprintf(t, sizeof t, "%d KM   %d CARS", m->vs.km, n);
  hud_ui_text(t, 1000.0f - hud_ui_text_width(t, 3.0f), 22, 3.0f, 1.0f, 0.55f, 0.15f, 1);
  VSL_EACH(i) {
    const big_place p = vsl_place(m, i);
    vsl_words(m, i, &p, 1);
  }
  if (m->vs.match_wait && f >= vsl_vs(m)) {
    static const char *const DOTS[4] = { "NOW LOADING", "NOW LOADING.", "NOW LOADING..", "NOW LOADING..." };
    const float w = hud_ui_text_width(DOTS[3], 2.4f);
    hud_ui_rrect(1000.0f - w - 12.0f, 737, w + 24.0f, 27, 4, 0.04f, 0.04f, 0.05f, 0.92f);
    hud_ui_text(DOTS[(clock / 20) % 4], 1000.0f - w, 742, 2.4f, 1.0f, 0.55f, 0.15f, 1);
  }
  hud_ui_end();
  VSL_EACH(i) {
    const big_place p = vsl_place(m, i);
    vsl_words(m, i, &p, 0);
  }
#undef VSL_EACH
  if (f > vsl_vs(m) && ID.pre_vs[0] >= 0) { /* the arcade's VS, made for the middle of the screen, between the sides (or on the edge of two lanes) */
    const int corners = n == 2 || (n == 4 && m->vs.match_teams), lanes = !corners && !m->vs.match_teams;
    const float z = corners ? 0.72f : lanes ? fmaxf(fminf(2.0f / (float)n, 0.5f), 0.28f) : 0.40f, cy = n == 2 ? 230.0f : lanes ? BIG_LIST_TOP + BIG_LIST_H / (float)n * (float)(n / 2) : 257.0f;
    anm_draw_xy(ID.pre_vs[0], match_overlay_frame(f - vsl_vs(m) - 1), 1, 321.0f - 320.0f * z, cy - 240.0f * z, z, z, NULL, 0);
  }
  anm_fill(0, 0, 0, 1.0f - fade);
}
