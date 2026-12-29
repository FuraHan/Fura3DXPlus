/* ---- the cars of a big local race coming in (included by menu.c; not in Lite). The arcade's screen (MENU_VS_MATCH) has places for four, so a race of
 * more shows them all at once in a list: in two columns, coming in from both sides in turn, or (NPC Versus: vs.match_duel) the player's own large on
 * the left and the rivals under each other on the right. The places are big_cell()'s (biglobby.h), in the HUD's 1024 x 768 points. ---- */
#define VSL_FIRST 10  /* the first car starts, then one every VSL_NEXT frames, each on its way for VSL_SLIDE */
#define VSL_NEXT 5
#define VSL_SLIDE 26
#define VSL_READ 95   /* frames from VS to the end */

static int vsl_on(const menu_state *m) { return m->vs.match_n > 4; }
static int vsl_vs(const menu_state *m) { return VSL_FIRST + VSL_NEXT * (m->vs.match_n - 1) + VSL_SLIDE + 4; }
static int vsl_end(const menu_state *m) { return vsl_vs(m) + VSL_READ; }
/* how far car i still is from its place: 1 out of the screen .. 0 there */
static float vsl_away(const menu_state *m, int i) {
  const float t = (float)(m->vs.match_t - VSL_FIRST - VSL_NEXT * i) / VSL_SLIDE;
  return t <= 0 ? 1.0f : t >= 1 ? 0.0f : (1 - t) * (1 - t) * (1 - t);
}
/* how far to the side that makes its row */
static float vsl_shift(const menu_state *m, int i, const big_place *p) {
  return vsl_away(m, i) * (p->right ? 1024.0f + anm_edge() + 40.0f - p->x : -(p->x + p->w + anm_edge() + 40.0f));
}

static int vsl_scene3d(const menu_state *m, menu_scene *s) {
  const float zero[3] = { 0, 0, 0 };
  s->env = 0;
  s->fov_x = 73.0f * DEG;
  s->eye[1] = 10.0f, s->eye[2] = 50.0f, s->at[1] = 3.0f;
  for (int i = 0; i < m->vs.match_n && s->n < MENU_MAX_CARS; ++i) {
    const big_place p = big_cell(m->vs.match_n, i, m->vs.match_duel);
    const int large = m->vs.match_duel && !i, face = p.right ? 1 : -1; /* (the nose towards where it drives) */
    const float dx = vsl_shift(m, i, &p), z = large ? 11.0f : fminf(p.h * 0.050f, m->vs.match_duel ? 3.6f : 4.2f);
    menu_car *c = &s->cars[s->n++];
    match_car(m, i, c);
    c->cp = large ? 2 : 1;
    c->cp_x = (p.car + dx) / 1.6f, c->cp_y = (p.y + p.h * (large ? 0.42f : 0.60f)) / 1.6f;
    const mat4 mm = tg_rotation(zero, 10.0f, -52.0f * (float)face, 0);
    for (int e = 0; e < 16; ++e) c->model[e] = e < 12 && e % 4 < 3 ? mm.m[e] * z : mm.m[e];
    /* the wheels turn with the way left (a tyre is about 3.2 units high) */
    const float a = -fabsf(dx) / (z * 0.9f * 3.2f), cs = cosf(a), sn = sinf(a);
    c->turned = c->driver = 1;
    for (int w = 0; w < 4; ++w) {
      const float t[16] = { 1, 0, 0, 0, 0, cs, sn, 0, 0, -sn, cs, 0, 0, 0, 0, 1 };
      memcpy(c->tyre[w], t, sizeof t);
    }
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

static void vsl_draw(const menu_state *m, int clock, float screen_w, float screen_h, void (*draw3d)(void *), void *ctx) {
  static const float COL[4][3] = { { 1.0f, 0.25f, 0.25f }, { 0.25f, 0.58f, 1.0f }, { 0.25f, 0.88f, 0.38f }, { 1.0f, 0.82f, 0.20f } }; /* (the seats', app.c's LOCAL_PCOL) */
  const int n = m->vs.match_n, f = m->vs.match_t, end = vsl_end(m), duel = m->vs.match_duel;
  const float fade = f < MATCH_FADE ? (float)(f + 1) / MATCH_FADE : f > end ? fmaxf(1.0f - (float)(f - end) / MATCH_FADE, 0) : 1.0f;
  char t[96];
  anm_fill(0, 0, 0, 1);
  if (ID.shogo_bg >= 0) anm_draw(ID.shogo_bg, 0, 1);
  hud_ui_begin(screen_w, screen_h);
  hud_ui_rect(-anm_edge(), 0, 1024.0f + 2.0f * anm_edge(), BIG_LIST_TOP - 10.0f, 0.04f, 0.04f, 0.05f, 0.92f);
  hud_ui_rect(-anm_edge(), BIG_LIST_TOP - 13.0f, 1024.0f + 2.0f * anm_edge(), 3.0f, 1.0f, 0.42f, 0.05f, 1);
  const char *start = menu_vs_ramp_name(m->vs.ramp);
  hud_ui_text(start, 24, 26, fit_px(start, 3.4f, 640), 1, 1, 1, 1);
  snprintf(t, sizeof t, "%d KM   %d CARS", m->vs.km, n);
  hud_ui_text(t, 1000.0f - hud_ui_text_width(t, 3.0f), 28, 3.0f, 1.0f, 0.55f, 0.15f, 1);
  for (int i = 0; i < n; ++i) {
    const big_place p = big_cell(n, i, duel);
    const float x = p.x + vsl_shift(m, i, &p), h = p.h - 6.0f;
    if (duel && !i) continue; /* (its plate is drawn over the car) */
    const int cpu = m->vs.match[i].cpu, mk = m->vs.match[i].maker, cr = m->vs.match[i].car;
    const float *c = COL[i & 3];
    hud_ui_rrect(x, p.y, p.w, h, 6, 0.05f, 0.05f, 0.06f, 0.78f);
    const float cw = 2.0f * (p.right && !duel ? p.x + p.w - p.car : p.car - p.x) - 10.0f; /* (lighter behind the car: a dark one shows) */
    hud_ui_rrect(p.car + x - p.x - 0.5f * cw, p.y + 3.0f, cw, h - 6.0f, 5, 0.66f, 0.68f, 0.71f, 0.85f);
    if (!cpu) hud_ui_rrect(p.right ? x + p.w - 8.0f : x, p.y, 8, h, 3, c[0], c[1], c[2], 1);
    if (mk < 0 || mk >= CARDB_ALL || cr < 0 || cr >= CARDB_NCARS[mk]) continue;
    const cardb_car *db = &CARDB_CARS[mk][cr];
    const float tx = x + p.text, px = duel ? fminf(h / 20.0f, 3.4f) : fminf(h / 31.0f, 3.4f), y = p.y + 0.5f * (h - (duel ? 17.0f : 27.0f) * px);
    snprintf(t, sizeof t, cpu ? "CPU %d" : "%dP", i + 1);
    hud_ui_text(t, tx, y, px, cpu ? 1 : c[0], cpu ? 1 : c[1], cpu ? 1 : c[2], 1);
    if (match_r35(mk, cr)) snprintf(t, sizeof t, "%d / %d", m->vs.match[i].power, m->vs.match[i].handling);
    else snprintf(t, sizeof t, "%d HP", car_tune_hp(db->hp, m->vs.match[i].power));
    hud_ui_text(t, tx + p.text_w - hud_ui_text_width(t, px * 0.85f), y + 0.5f * px, px * 0.85f, 1.0f, 0.55f, 0.15f, 1);
    menu_car_name(mk, cr, m->vs.match[i].color, t, sizeof t);
    char *code = strstr(t, " ["); /* (the chassis) */
    if (code) *code = 0;
    char *model = t;
    if (!duel && (model = strchr(t, ' '))) { /* (narrower, and higher: the brand has a line of its own) */
      *model++ = 0;
      hud_ui_text(t, tx, y + 10.0f * px, px * 0.8f, 0.75f, 0.75f, 0.75f, 1);
    }
    if (model) hud_ui_text(model, tx, y + (duel ? 10.0f : 19.5f) * px, fit_px(model, px * 0.85f, p.text_w), 1, 1, 1, 1);
  }
  if (m->vs.match_wait && f >= vsl_vs(m)) {
    static const char *const DOTS[4] = { "NOW LOADING", "NOW LOADING.", "NOW LOADING..", "NOW LOADING..." };
    hud_ui_text(DOTS[(clock / 20) % 4], 1000.0f - hud_ui_text_width(DOTS[3], 2.6f), 744, 2.6f, 1.0f, 0.55f, 0.15f, 1);
  }
  hud_ui_end();
  if (draw3d) draw3d(ctx);
  if (duel) {
    const big_place p = big_cell(n, 0, 1);
    match_plate(m, 0, (p.x + vsl_shift(m, 0, &p) + 0.5f * p.w) / 1.6f - 1.0f, (p.y + p.h * 0.56f + 107.0f) / 1.6f, 1, 1);
  }
  if (f > vsl_vs(m) && ID.pre_vs[0] >= 0) { /* the arcade's VS, made for the middle of the screen, on the line between the sides */
    const float z = duel ? 0.6f : 0.5f, cx = (big_cell(n, 1, duel).x - (duel ? 50.0f : 10.0f)) / 1.6f;
    anm_draw_xy(ID.pre_vs[0], match_overlay_frame(f - vsl_vs(m) - 1), 1, cx - 320.0f * z, (BIG_LIST_TOP + 0.5f * BIG_LIST_H) / 1.6f - 240.0f * z, z, z, NULL, 0);
  }
  anm_fill(0, 0, 0, 1.0f - fade);
}
