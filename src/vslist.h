/* ---- the cars of a big local race coming in (included by menu.c; not in Lite). The arcade's screen (MENU_VS_MATCH) has places for four, so a race of
 * more shows them all at once in a list of lanes in each car's paint: in two columns, coming in from both sides in turn, or (NPC Versus: vs.match_duel)
 * the player's own large on the left and the rivals under each other on the right. Each car drives in as on the arcade's screen (BATTLE), its lane
 * behind it. The places are big_cell()'s (biglobby.h), 640 x 480. ---- */
#define VSL_FIRST 10  /* the first car starts, then one every VSL_NEXT frames */
#define VSL_NEXT 5
#define VSL_TURN 46   /* of its way in: it turns to the viewer, and its lane goes on under it to its end */
#define VSL_NAME 52   /* the lane is past the words: they show */
#define VSL_STOP 66   /* it stands */
#define VSL_READ 70   /* frames from VS to the end */
#define VSL_UNIT 0.554f /* a small car's unit at size 1 (menu_car.cp), in points */

static int vsl_on(const menu_state *m) { return m->vs.match_n > 4; }
static int vsl_from(int i) { return VSL_FIRST + VSL_NEXT * i; }
static int vsl_vs(const menu_state *m) { return vsl_from(m->vs.match_n - 1) + VSL_STOP; }
static int vsl_end(const menu_state *m) { return vsl_vs(m) + VSL_READ; }
static float vsl_ease(float t) { return t <= 0 ? 0.0f : t >= 1 ? 1.0f : t * t * (3 - 2 * t); }
static const battle_frame *vsl_frame(int f) { return &BATTLE[f < 0 ? 0 : f >= BATTLE_FRAMES ? BATTLE_FRAMES - 1 : f]; }

/* what the car's distance from the camera (1000 off) makes of its way on frame f: further back at the start, smaller */
static float vsl_depth(const big_place *p, int f) { return 1000.0f / (1000.0f - p->size * (vsl_frame(f)->body[14] - vsl_frame(BATTLE_FRAMES)->body[14])); }
/* what the way in is stretched by, for the car to start outside a wide screen too */
static float vsl_stretch(const big_place *p) {
  const float edge = anm_edge() / 1.6f, out = (p->right ? 640.0f + edge - p->car : p->car + edge) / (p->size * VSL_UNIT * vsl_depth(p, 0)) + 31.0f; /* (31: half a car, and a bit) */
  return fmaxf(out / (BATTLE[0].body[12] - vsl_frame(BATTLE_FRAMES)->body[12]), 1.0f);
}
/* how far the car still is from its place on its frame f, in points */
static float vsl_away(const big_place *p, int f) {
  return (vsl_frame(f)->body[12] - vsl_frame(BATTLE_FRAMES)->body[12]) * vsl_stretch(p) * p->size * VSL_UNIT * vsl_depth(p, f);
}

static int vsl_scene3d(const menu_state *m, menu_scene *s) {
  s->env = 0;
  s->fov_x = 73.0f * DEG;
  s->eye[1] = 10.0f, s->eye[2] = 50.0f, s->at[1] = 3.0f;
  for (int i = 0; i < m->vs.match_n && s->n < MENU_MAX_CARS; ++i) {
    const big_place p = big_cell(m->vs.match_n, i, m->vs.match_duel);
    const int large = m->vs.match_duel && !i, flip = !p.right;
    const battle_frame *bf = vsl_frame(m->vs.match_t - vsl_from(i)), *end = vsl_frame(BATTLE_FRAMES);
    menu_car *c = &s->cars[s->n++];
    match_car(m, i, c);
    c->cp = large ? 2 : 1;
    c->cp_x = p.car, c->cp_y = p.y + p.h * (large ? 0.41f : 0.60f);
    float b[16];
    memcpy(b, bf->body, sizeof b);
    b[12] = (b[12] - end->body[12]) * vsl_stretch(&p), b[13] -= end->body[13], b[14] -= end->body[14];
    for (int e = 0; e < 16 && flip; ++e) /* (from the left: mirrored, as match_car_matrix) */
      if ((e / 4 == 0) != (e % 4 == 0)) b[e] = -b[e];
    const float z = p.size, a = (large ? 9.0f : 13.0f) * DEG, cs = z * cosf(a), sn = z * sinf(a);
    const float seen[16] = { z, 0, 0, 0, 0, cs, sn, 0, 0, -sn, cs, 0, 0, 0, 0, 1 }; /* (its size, and a little from above) */
    match_mul(c->model, b, seen);
    c->driver = 1;
    match_wheels(c, bf, flip);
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

/* car i's lane: from its side of the screen to just behind the car, and on to its slanted end as the car turns and stops */
static void vsl_lane(const menu_state *m, int i, const big_place *p, int large) {
  const int f = m->vs.match_t - vsl_from(i), mk = m->vs.match[i].maker, cr = m->vs.match[i].car, co = m->vs.match[i].color;
  if (f < 0) return;
  const cardb_car *c = &CARDB_CARS[mk][cr];
  int paint = anm_sprite(color_of(mk, cr, co >= 0 && co < c->ncolors ? co : 0, m->vs.match[i].ccolor)->swatch);
  if (paint < 0) paint = anm_sprite(CARDB_CARS[0][0].colors[0].swatch); /* (a paint without its chip in this build) */
  const float side = p->right ? 1.0f : -1.0f, h = large ? 176.0f : p->h - 3.0f, y = large ? p->y + 84.0f : p->y + 1.5f, lean = large ? 60.0f : 0.45f * h;
  const float in = fabsf(p->car - p->end), at = p->car + side * (vsl_away(p, f) + 10.0f - (in + 10.0f) * vsl_ease((float)(f - VSL_TURN) / 26.0f));
  const float far = p->right ? 640.0f + anm_edge() / 1.6f + lean : -anm_edge() / 1.6f - lean, x0 = fminf(at, far), x1 = fmaxf(at, far);
  if ((far - at) * side <= 0) return;
  static const float CHIP[2][4] = { { 40, 19, 88, 21 }, { 40, 31, 88, 43 } }, SHADE[2][4] = { { 1, 1, 1, 1 }, { 0.55f, 0.55f, 0.55f, 1 } }, CUT[3] = { 0, 0.12f, 1 }; /* (its bright upper edge; its face, dark enough for white words) */
  for (int k = 0; k < 2; ++k) {
    const float to[4] = { x0, y + CUT[k] * h, x1, y + CUT[k + 1] * h }, off[2] = { lean * (0.5f - CUT[k]), lean * (0.5f - CUT[k + 1]) };
    anm_draw_part_lean(paint, CHIP[k], to, off, SHADE[k]);
  }
}

/* the words on car i's lane: hud 1 who it is (and the name of a car without its logo), 0 the logo and the power in the plate's own digits */
static void vsl_words(const menu_state *m, int i, const big_place *p, int hud) {
  const int mk = m->vs.match[i].maker, cr = m->vs.match[i].car, duel = m->vs.match_duel;
  const cardb_car *c = &CARDB_CARS[mk][cr];
  const float a = vsl_ease((float)(m->vs.match_t - vsl_from(i) - VSL_NAME) / 9.0f), mid = p->y + 0.5f * p->h, s = 1.15f;
  if (a <= 0) return;
  /* one line on a rival's lane, two in the narrower columns */
  const float y1 = duel ? mid : mid - 0.19f * p->h, y2 = duel ? mid : mid + 0.23f * p->h, big = duel ? (p->h > 50 ? 1.25f : 0.98f) : fminf(1.12f, p->h / 60.0f);
  const float logo_x = p->text + (duel ? 120.0f : 60.0f);
  const int logo = anm_sprite(cardb_plate(c, m->vs.match[i].color));
  char t[96];
  if (hud) {
    const float px = duel ? (p->h > 50 ? 3.4f : 2.8f) : 3.6f;
    snprintf(t, sizeof t, m->vs.match[i].cpu ? "CPU %d" : "%dP", i + 1);
    hud_ui_text(t, p->text * 1.6f, y1 * 1.6f - 3.5f * px, px, 1, 1, 1, a);
    if (logo >= 0) return;
    menu_car_name(mk, cr, m->vs.match[i].color, t, sizeof t);
    const float w = duel ? 180.0f : 260.0f, q = fit_px(t, 2.4f, w);
    hud_ui_text(t, logo_x * 1.6f - 0.5f * hud_ui_text_width(t, q), y2 * 1.6f - 3.5f * q, q, 1, 1, 1, a);
    return;
  }
  const float at[6] = { logo_x - 64.0f * big, y2 - 16.0f * big, big, 0, 0, big };
  if (logo >= 0) anm_draw_sprite_xf(logo, at, a);
  int plate[5] = { -1, -1, -1, -1, -1 };
  const int r35 = match_r35(mk, cr), word = anm_sprites(ID.plate, plate, 5) > 4 ? plate[4] : -1; /* (the plate's "HP") */
  if (r35) snprintf(t, sizeof t, "%d-%d", m->vs.match[i].power, m->vs.match[i].handling);
  else snprintf(t, sizeof t, "%d", car_tune_hp(c->hp, m->vs.match[i].power));
  float x = p->text + p->text_w - (r35 ? 0.0f : 20.0f * s) - 8.0f * s * (float)strlen(t) - 2.0f;
  for (const char *q = t; *q; ++q, x += 8.0f * s) {
    const float d[6] = { x, y1 - 7.5f * s, s, 0, 0, s };
    anm_draw_sprite_xf(anm_sprite(CARD_GLYPH2 + (*q == '-' ? 10 : *q - '0')), d, a);
  }
  const float d[6] = { p->text + p->text_w - 24.0f * s, y1 - 4.5f * s, s, 0, 0, s };
  if (!r35 && word >= 0) anm_draw_sprite_xf(word, d, a);
}

static void vsl_draw(const menu_state *m, int clock, float screen_w, float screen_h, void (*draw3d)(void *), void *ctx) {
  const int n = m->vs.match_n, f = m->vs.match_t, end = vsl_end(m), duel = m->vs.match_duel;
  const float fade = f < MATCH_FADE ? (float)(f + 1) / MATCH_FADE : f > end ? fmaxf(1.0f - (float)(f - end) / MATCH_FADE, 0) : 1.0f, edge = anm_edge();
  char t[64];
  anm_fill(0, 0, 0, 1);
  if (ID.shogo_bg >= 0) anm_draw(ID.shogo_bg, 0, 1);
#define VSL_EACH(i) for (int i = 0; i < n; ++i) if (m->vs.match[i].maker >= 0 && m->vs.match[i].maker < CARDB_ALL && m->vs.match[i].car >= 0 && m->vs.match[i].car < CARDB_NCARS[m->vs.match[i].maker])
  VSL_EACH(i) {
    const big_place p = big_cell(n, i, duel);
    vsl_lane(m, i, &p, duel && !i);
  }
  if (draw3d) draw3d(ctx);
  hud_ui_begin(screen_w, screen_h);
  hud_ui_rect(-edge, 0, 1024.0f + 2.0f * edge, 66, 0.04f, 0.04f, 0.05f, 0.92f);
  hud_ui_rect(-edge, 64, 1024.0f + 2.0f * edge, 3, 1.0f, 0.42f, 0.05f, 1);
  const char *start = menu_vs_ramp_name(m->vs.ramp);
  hud_ui_text(start, 24, 20, fit_px(start, 3.4f, 640), 1, 1, 1, 1);
  snprintf(t, sizeof t, "%d KM   %d CARS", m->vs.km, n);
  hud_ui_text(t, 1000.0f - hud_ui_text_width(t, 3.0f), 22, 3.0f, 1.0f, 0.55f, 0.15f, 1);
  VSL_EACH(i) {
    const big_place p = big_cell(n, i, duel);
    if (!duel || i) vsl_words(m, i, &p, 1);
  }
  if (m->vs.match_wait && f >= vsl_vs(m)) {
    static const char *const DOTS[4] = { "NOW LOADING", "NOW LOADING.", "NOW LOADING..", "NOW LOADING..." };
    const float w = hud_ui_text_width(DOTS[3], 2.4f);
    hud_ui_rrect(1000.0f - w - 12.0f, 737, w + 24.0f, 27, 4, 0.04f, 0.04f, 0.05f, 0.92f);
    hud_ui_text(DOTS[(clock / 20) % 4], 1000.0f - w, 742, 2.4f, 1.0f, 0.55f, 0.15f, 1);
  }
  hud_ui_end();
  VSL_EACH(i) {
    const big_place p = big_cell(n, i, duel);
    if (!duel || i) vsl_words(m, i, &p, 0);
    else { /* the player's own: the arcade's plate, unfolding under its lane */
      const float open = vsl_ease((float)(f - vsl_from(0) - VSL_NAME) / 9.0f);
      if (open > 0.05f) match_plate(m, 0, p.car, 390, open > 0.95f ? 1.0f : open, 1);
    }
  }
#undef VSL_EACH
  if (f > vsl_vs(m) && ID.pre_vs[0] >= 0) { /* the arcade's VS, made for the middle of the screen, between the sides */
    const float z = duel ? 0.62f : 0.40f, cx = duel ? 252.0f : 321.0f, cy = duel ? 248.0f : 257.0f;
    anm_draw_xy(ID.pre_vs[0], match_overlay_frame(f - vsl_vs(m) - 1), 1, cx - 320.0f * z, cy - 240.0f * z, z, z, NULL, 0);
  }
  anm_fill(0, 0, 0, 1.0f - fade);
}
