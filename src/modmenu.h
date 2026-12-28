/* ---- MODS (included by menu.c; MENU_MODS, EXTRAS' second): the player's own liveries, name plates and music packs, a tab each. A list on the left
 * with "New ..." as its last row, the chosen one large on the right and what can be done with it; the editors take the whole screen (md.mode). The
 * files are src/s3mod.h's; nothing here writes over a file it did not make.
 * Every screen is a list of buttons made anew each step and each frame (md_build): the pointer takes the one under it, the pad moves between them by
 * where they are, OK does one (md_do). Places are the HUD's 1024 x 768 points, and more at both sides on a wide screen (md_x0, md_x1). ---- */
#include "app.h"
#include "livery.h"
#include "s3mod.h"

enum { MD_LIVERIES, MD_PLATES, MD_MUSIC, MD_TABS, MD_SONGS = MD_TABS, MD_LISTS }; /* the tabs; the lists: theirs, and the songs of the pack being edited */
enum { MD_LIST, MD_EDIT_PLATE, MD_EDIT_MUSIC, MD_EDIT_LIVERY };
/* the buttons: general ones, then a range each for the rows, the tabs, the text keys ... */
enum { MB_NONE, MB_NEW, MB_OWN, MB_TEMPLATE, MB_IMPORT, MB_USE, MB_EDIT, MB_EXPORT, MB_DELETE, MB_CAR,
       MB_ADD, MB_LISTEN, MB_UP, MB_DOWN, MB_TITLE, MB_REMOVE, MB_COVER,
       MB_HIDE, MB_RESET, MB_RESET_ALL, MB_PICTURE, MB_FLIP, MB_COPY, MB_OTHER, MB_UNDO, MB_FILL,
       MB_INFO, MB_NAME, MB_MAKER, MB_ABOUT, MB_DONE, MB_YES, MB_NO,
       MB_SPACE, MB_CASE, MB_ERASE, MB_BEFORE, MB_AFTER, MB_QUIETER, MB_LOUDER, MB_TEXT_OK, MB_TEXT_NO,
       MB_TOOL = 900, MB_STEP = 910,
       MB_ROW = 1000, MB_TAB = 2000, MB_KEY = 3000, MB_PART = 4000, MB_SIDE = 5000, MB_LAYER = 6000, MB_COLOR = 7000, MB_SONG = 8000, MB_FILE = 9000 };
enum { TOOL_MOVE, TOOL_SIZE, TOOL_TURN, TOOL_SEEN }; /* the editors' tools (MB_TOOL + these); MB_STEP + 0..3: a small step with the one chosen */
enum { DRAG_NONE, DRAG_PRESS, DRAG_MOVE, DRAG_LOOK, DRAG_VIEW, DRAG_SIZE, DRAG_TURN }; /* a press (a button's, a list's), the thing chosen, the car turned, the sheet, a corner, the knob */
#define MD_UNDO 24
#define MD_BTNS 96
#define MD_FILES 256
#define MD_FILE_ROWS 6

/* how a button looks */
enum { BT_PLAIN, BT_MAIN, BT_RED, BT_ROW, BT_TAB, BT_LAYER, BT_SONG, BT_COLOR, BT_FIELD, BT_FILE };
enum { SIGN_NONE, SIGN_LEFT, SIGN_RIGHT, SIGN_UP, SIGN_DOWN, SIGN_PLAY, SIGN_STOP };
typedef struct { float x, y, w, h; int id, look, sign, on, dim; char text[S3_TEXT(55)]; } md_btn; /* on: lit as chosen; sign: the options' orange arrow before its words, or alone */

static struct {
  int mode, tab, row[MD_LISTS], top[MD_LISTS], focus;
  int keys;          /* the pad or the keys were used last: the button in focus has its ring */
  int sure;          /* asked in a box: is this button meant (YES, NO) */
  int card;          /* the box with the name, the maker and the words about it */
  int tool, hold, hold_id; /* the editors' tool; a step's button held down */
  char msg[300]; int msg_t, msg_bad;
  /* a file asked of the platform (menu_mods_pick), and which button asked; one to copy out (menu_mods_out) */
  const char *want; int want_for; char out[1300], out2[1300];
  struct { int on, n, top; char (*name)[256]; } files; /* the box with the files of mods/files, where the platform has no window for them (menu_mods_file_list) */
  struct { int on, shift, back, phone, at; size_t size; char buf[S3_TEXT(120)], title[40]; char *to; } text; /* size: the room for it (S3_LETTERS); phone: Android's own keyboard has it (1 to be asked for, 2 asked); at: where in buf the cursor is */
  /* the pointer: a press on nothing drags. DRAG_*; w0, turn0: the size and turn of what its corner or knob is held by, as they were */
  int drag, moved, scroll; void *finger; float px, py, sx, sy, w0, turn0;
  float wheel, wx, wy;
  struct { char file[300], name[S3_TEXT(32)], maker[S3_TEXT(24)]; uint32_t tex; long used; } thumb[12]; long tick, thumb_at; /* the plates' pictures, small, and their names, for the list */
  int grab;          /* MOVE: the pad's arrows move the thing chosen */
  /* the chosen entry as shown on the right */
  int seen_tab, seen_row, still, shown; /* (shown: the livery on the car, until the next one is read) */ s3_info info; uint32_t pic; int pic_w, pic_h;
  /* the plate editor */
  struct { int i, part, dirty; hud_plate_layout lay; } pl;
  /* the liveries: the car (own: one of the garage's, -1 any; used: which), its liveries (slot: 1 to LIV_SLOTS), and the editor's (side: LIV_FLAT + 1 looks
   * all round; rest: steps since the last change; zoom, mid: how close the sheet is looked at, and where; at: where on it the picture chosen was moved
   * to, on the car or beside it; qx, qy: the second finger) */
  struct {
    int set, own, mk, cr, col; long long used;
    int n; signed char slot[LIV_SLOTS], locked[LIV_SLOTS]; char name[LIV_SLOTS][S3_TEXT(32)], maker[LIV_SLOTS][S3_TEXT(24)]; /* a row each */
    livery l, undo[MD_UNDO];
    char id[32];
    int editing, side, layer, ltop, n_undo, dirty, bake, rest, colors;
    float yaw, pitch, zoom, mid[2], at[2], qx, qy; void *finger2;
  } lv;
  int mu, listen; /* the music editor: the pack, and the song played (1..; 0 none) */
} md;

static void md_say(int bad, const char *fmt, ...) {
  va_list a;
  va_start(a, fmt);
  vsnprintf(md.msg, sizeof md.msg, fmt, a);
  va_end(a);
  s3_clean(md.msg, sizeof md.msg); /* (a name it cut in the middle of a letter) */
  md.msg_t = 420, md.msg_bad = bad;
  if (bad) fprintf(stderr, "mods: %s\n", md.msg);
}

#define MD_NO_WRITE "The mods folder cannot be written"
#define MD_NOT_KEPT "Not saved: the mods folder cannot be written"
#define MD_NO_PICTURE "%s cannot be used: not a picture, or under 8 or over 4096 pixels a side"

/* ---- where things are ---- */

static float md_wide(void) { const float e = 512.0f * (WIDE_ZOOM - 1.0f); return e > 190.0f ? 190.0f : e; } /* (a phone's longer ends stay free) */
static float md_x0(void) { return 26.0f - 0.9f * md_wide(); }
static float md_x1(void) { return 1024.0f - md_x0(); }
#define MD_T 134.0f /* under the top bar */
#define MD_B 664.0f /* over the bottom bar */
static float md_list_w(void) { return 395.0f + 74.0f * fminf(md_wide() / 170.0f, 1.0f); }
static float md_side_w(void) { return 250.0f + 70.0f * fminf(md_wide() / 170.0f, 1.0f); } /* the editors' column at the right */
static float md_right(void) { return md_x0() + md_list_w() + 26.0f + 0.05f * md_wide(); } /* a tab's right side: from here to md_x1 */
static float md_work_w(void) { return md_x1() - md_x0() - md_side_w() - 26.0f; }
static float md_row_y(int list) { return list == MD_LIVERIES ? 204.0f : MD_T; }
static float md_row_step(int list) { return list == MD_SONGS ? 65.0f : 82.0f; }
static int md_shown(int list) { return list == MD_LIVERIES ? 5 : list == MD_SONGS ? 7 : 6; } /* rows at once */

/* ---- the entries ---- */

static int md_count(int tab) {
  return tab == MD_PLATES ? 1 + hud_plates() : tab == MD_MUSIC ? music_packs() : tab == MD_SONGS ? music_at(md.mu)->n : md.lv.n;
}
static int md_lines(int list) { return md_count(list) + (list == MD_SONGS ? music_waiting(md.mu, -1, NULL, NULL) : 1); } /* (with the songs still being converted, or the "New" row) */
static int md_list(void) { return md.mode == MD_EDIT_MUSIC ? MD_SONGS : md.tab; }
static int md_rows(void) { return (md.mode == MD_LIST || md.mode == MD_EDIT_MUSIC) && !md.text.on && !md.sure && !md.card && !md.files.on; } /* (a list is on the screen) */
static int md_new_row(void) { return md.mode == MD_LIST && md.row[md.tab] >= md_count(md.tab); }
static const char *md_listen(void) {
  if (md.mode == MD_LIST ? md.tab != MD_MUSIC || md_new_row() : md.mode != MD_EDIT_MUSIC) return NULL;
  return md.listen > 0 && md.mu < music_packs() && md.listen <= music_at(md.mu)->n ? music_at(md.mu)->path[md.listen - 1] : NULL;
}
static void md_forget(void) { /* the entry on the right read again */
  if (md.pic) glDeleteTextures(1, &md.pic);
  md.pic = 0, md.seen_tab = -1, md.still = 0;
}
static void md_file_name(char *s) { /* number_86.png as "Number 86" */
  if (strrchr(s, '.')) *strrchr(s, '.') = 0;
  if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 32);
  for (; *s; ++s)
    if (*s == '_') *s = ' ';
}
static void md_entry(int tab, int i, char *out, size_t n) {
  if (tab == MD_PLATES && i > 0) {
    snprintf(out, n, "%s", hud_plate_file(i - 1)), md_file_name(out);
    for (int k = 0; k < 12; ++k)
      if (md.thumb[k].name[0] && !strcmp(md.thumb[k].file, hud_plate_file(i - 1))) snprintf(out, n, "%s", md.thumb[k].name);
  }
  else if (tab == MD_PLATES) snprintf(out, n, "ARCADE PLATE");
  else if (tab == MD_MUSIC) snprintf(out, n, "%s", music_at(i)->info.name[0] ? music_at(i)->info.name : music_at(i)->id);
  else if (tab == MD_SONGS) snprintf(out, n, "%s", music_at(md.mu)->song[i].title);
  else snprintf(out, n, "%s", md.lv.name[i][0] ? md.lv.name[i] : "No name");
}
static int md_slot(const menu_own *o) { return o->car + MENU_GARAGE_CARS * o->dup; } /* (menu_slot's, of one of the garage's cars) */
static int md_lv_in_use(const menu_state *m, int slot);
static int md_in_use(const menu_state *m, int tab, int i) {
  if (tab == MD_MUSIC) { /* (every car in the garage has it) */
    int n = 0;
    for (int k = 0; k < m->n_own; ++k) n += music_by_key(m->music_car[m->own[k].maker][md_slot(&m->own[k])]) == music_at(i);
    return n > 0 && n == m->n_own;
  }
  return tab == MD_PLATES ? hud_plate_now() == i - 1 : md_lv_in_use(m, md.lv.slot[i]);
}
/* a plate's picture for the list, made small: a few read at a time, the ones longest not drawn go. 0 not yet */
static uint32_t md_thumb(int plate) {
  const char *file = hud_plate_file(plate);
  int at = 0;
  for (int i = 0; i < 12; ++i) {
    if (!strcmp(md.thumb[i].file, file)) return md.thumb[i].used = md.tick, md.thumb[i].tex;
    if (md.thumb[i].used < md.thumb[at].used) at = i;
  }
  if (md.tick - md.thumb_at < 3) return 0;
  md.thumb_at = md.tick;
  if (md.thumb[at].tex) glDeleteTextures(1, &md.thumb[at].tex);
  snprintf(md.thumb[at].file, sizeof md.thumb[at].file, "%s", file);
  md.thumb[at].tex = 0, md.thumb[at].used = md.tick;
  char path[1500];
  size_t n;
  int w, h;
  s3_info info = { 0 };
  hud_plate_path(plate, 1, path, sizeof path);
  char *json = (char *)s3_read(path, NULL, 1u << 20);
  if (json) s3_info_read(json, &info);
  free(json);
  memcpy(md.thumb[at].name, info.name, sizeof info.name), memcpy(md.thumb[at].maker, info.maker, sizeof info.maker);
  hud_plate_path(plate, 0, path, sizeof path);
  uint8_t *b = s3_read(path, &n, 64u << 20);
  unsigned char *px = b ? hud_picture(b, n, &w, &h) : NULL;
  free(b);
  if (!px) return 0;
  hud_picture_shrink(px, &w, &h, w > 512 ? w / 256 : 1);
  md.thumb[at].tex = hud_picture_tex(px, w, h);
  free(px);
  return md.thumb[at].tex;
}
static void md_thumbs_forget(void) {
  for (int i = 0; i < 12; ++i) {
    if (md.thumb[i].tex) glDeleteTextures(1, &md.thumb[i].tex);
    memset(&md.thumb[i], 0, sizeof md.thumb[i]);
  }
}
static const char *md_car_id(const menu_state *m);
static void md_look(const menu_state *m) {
  const int tab = md.tab, i = md.row[tab];
  if (md.seen_tab == tab && md.seen_row == i) {
    if (++md.still != 8 || md.pic) return; /* (a list run through does not load every picture) */
    char path[1500];
    if (tab == MD_PLATES && i > 0 && i < md_count(tab)) {
      hud_plate_path(i - 1, 0, path, sizeof path);
      md.pic = hud_picture_file(path, &md.pic_w, &md.pic_h);
      if (!md.pic) md_say(1, "%s cannot be used: not a picture, or too large", hud_plate_file(i - 1));
    }
    return;
  }
  md_forget();
  md.seen_tab = tab, md.seen_row = i;
  if (tab == MD_MUSIC) md.mu = i < music_packs() ? i : 0, md.listen = 0;
  memset(&md.info, 0, sizeof md.info);
  char path[1500];
  char *json = NULL;
  if (tab == MD_PLATES && i > 0 && i < md_count(tab)) hud_plate_path(i - 1, 1, path, sizeof path), json = (char *)s3_read(path, NULL, 1u << 20);
  if (json) s3_info_read(json, &md.info);
  free(json);
  if (tab == MD_MUSIC && i < music_packs()) md.info = music_at(i)->info;
  livery l;
  if (tab == MD_LIVERIES && i < md.lv.n && liv_read(md_car_id(m), md.lv.slot[i], &l)) md.info = l.info;
}
static void md_look_now(void) { /* (a plate just made goes straight to its editor: its picture and words are read first) */
  if (md.tab != MD_PLATES) return;
  md_look(NULL);
  for (md.still = 7; !md.pic && md.still < 8;) md_look(NULL);
}
static void md_select(int tab, int row) {
  const int n = md_lines(tab), shown = md_shown(tab), rows = tab == MD_SONGS ? md_count(tab) : n;
  row = row >= rows ? rows - 1 : row;
  md.row[tab] = row = row < 0 ? 0 : row;
  if (row < md.top[tab]) md.top[tab] = row;
  if (row >= md.top[tab] + shown) md.top[tab] = row - shown + 1;
  if (row == rows - 1 && rows < n) md.top[tab] = n - shown < row ? n - shown : row; /* (past the last song: the ones on their way) */
  if (md.top[tab] > n - shown) md.top[tab] = n > shown ? n - shown : 0;
}

/* a file name that is not taken in dir: base, base_2, base_3 ... and the ending */
static void md_free_name(const char *dir, const char *base, const char *ext, char *out, size_t n) {
  char p[1500];
  for (int k = 1; k < 10000; ++k) {
    if (k == 1) snprintf(out, n, "%s%s", base, ext);
    else snprintf(out, n, "%s_%d%s", base, k, ext);
    snprintf(p, sizeof p, "%s/%s", dir, out);
    if (!s3_exists(p)) return;
  }
}
/* where an export goes: mods/exports/<its name>.f3mod */
static void md_export_path(const char *name, char *out, size_t n) {
  char base[48], file[64];
  s3_slug(name, "mod", base, sizeof base);
  md_free_name(s3_exports(), base, S3_EXT, file, sizeof file);
  snprintf(out, n, "%s/%s", s3_exports(), file);
}
static void md_exported(const char *path) {
  snprintf(md.out, sizeof md.out, "%s", path);
  md_say(0, "Saved: mods/exports/%s", s3_base(path));
  snd_menu(SND_START);
}

/* ---- name plates ---- */

/* what a plate's file beside it says: who made it, and where its parts are */
static int md_plate_write(int i, const s3_info *info, const hud_plate_layout *l) {
  char path[1500], tmp[1520];
  hud_plate_path(i, 1, path, sizeof path);
  snprintf(tmp, sizeof tmp, "%s.new", path);
  FILE *f = fopen(tmp, "w");
  if (!f) return -1;
  s3_info o = *info;
  o.type = S3_PLATE, o.car[0] = 0;
  fputs("{\n", f);
  s3_info_write(f, &o);
  fprintf(f, ",\n  \"picture\": \"plate%s\",\n  \"parts\": [", strrchr(hud_plate_file(i), '.'));
  for (int p = 0; p < HUD_PARTS; ++p) {
    char line[96];
    snprintf(line, sizeof line, "%s %.2f %.2f %.3f %d", HUD_PART_NAME[p], (double)l->part[p].x, (double)l->part[p].y, (double)l->part[p].size, !l->part[p].off);
    fputs(p ? ", " : "", f), s3_json_quote(f, line);
  }
  fputs("]\n}\n", f);
  const int bad = fclose(f) != 0;
#ifdef _WIN32
  if (!bad) remove(path);
#endif
  if (bad || rename(tmp, path) != 0) {
    remove(tmp);
    return -1;
  }
  return 0;
}
/* a picture's bytes (and a .f3mod's manifest) as a new plate in the folder, chosen in the list */
static int md_plate_add(const char *name, const char *ext, const void *b, size_t n, const char *json) {
  char base[80], file[100], path[1500];
  int w, h;
  unsigned char *px = hud_picture(b, n, &w, &h);
  if (!px) return -1;
  free(px);
  s3_slug(name, "plate", base, sizeof base);
  if (!strncasecmp(base, "template", 8)) memmove(base + 3, base, strlen(base) < 70 ? strlen(base) + 1 : 70), base[73] = 0, memcpy(base, "my_", 3); /* (the game passes over template*) */
  s3_mkdirs(hud_plate_dir());
  char was[300];
  snprintf(was, sizeof was, "%s", hud_plate_file(hud_plate_now()));
  const int arcade = hud_plate_now() < 0;
  for (int k = 1; k < 10000; ++k) { /* (its .json's name free too) */
    if (k == 1) snprintf(file, sizeof file, "%s", base);
    else snprintf(file, sizeof file, "%s_%d", base, k);
    int taken = 0;
    static const char *const ENDS[4] = { ".png", ".jpg", ".jpeg", ".json" };
    for (int e = 0; e < 4; ++e) snprintf(path, sizeof path, "%s/%s%s", hud_plate_dir(), file, ENDS[e]), taken |= s3_exists(path);
    if (!taken) break;
  }
  snprintf(file + strlen(file), sizeof file - strlen(file), "%s", ext);
  snprintf(path, sizeof path, "%s/%s", hud_plate_dir(), file);
  if (s3_write(path, b, n) != 0) return -1;
  hud_plates_scan();
  hud_plate_use(arcade ? -1 : hud_plate_find(was)); /* (the list moved: the one in use is still in use) */
  const int i = hud_plate_find(file);
  if (json && i >= 0) {
    s3_info info;
    hud_plate_layout l;
    s3_info_read(json, &info), hud_plate_layout_read(json, &l);
    md_plate_write(i, &info, &l);
  }
  md_select(MD_PLATES, i + 1), md_forget(), md_thumbs_forget();
  return i;
}
/* a new one: a plain dark plate at the size for a 4K screen, to move the parts on or to put a picture under */
static void md_plate_edit(int i);
static void md_plate_new(void) {
  const int W = HUD_PLATE_W, H = HUD_PLATE_H, R = 36;
  unsigned char *px = malloc((size_t)W * H * 4);
  if (!px) return;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      unsigned char *p = px + ((size_t)y * W + x) * 4;
      const float dx = x < R ? R - x - 0.5f : x >= W - R ? x - (W - R) + 0.5f : 0, dy = y < R ? R - y - 0.5f : y >= H - R ? y - (H - R) + 0.5f : 0;
      const float a = R - sqrtf(dx * dx + dy * dy);
      p[0] = p[1] = p[2] = (unsigned char)(24 + 20 * (H - y) / H);
      p[3] = (unsigned char)(a <= 0 ? 0 : a >= 1 ? 235 : a * 235);
    }
  size_t n = 0;
  uint8_t *png = s3_png(px, W, H, 0, &n);
  const int i = png ? md_plate_add("my_plate", ".png", png, n, NULL) : -1;
  free(px), free(png);
  if (i < 0) md_say(1, MD_NO_WRITE);
  else md_plate_edit(i), snd_menu(SND_SELECT);
}
static void md_plate_export(int i) {
  char pic[1500], json[1500], to[1300], why[96], inside[16];
  hud_plate_layout l;
  hud_plate_path(i, 0, pic, sizeof pic), hud_plate_path(i, 1, json, sizeof json);
  hud_plate_layout_of(i, &l);
  if (!md.info.name[0]) snprintf(why, sizeof why, "%s", hud_plate_file(i)), md_file_name(why), snprintf(md.info.name, sizeof md.info.name, "%s", s3_clean(why, sizeof md.info.name)); /* (what the list calls it) */
  if (md_plate_write(i, &md.info, &l) != 0) {
    md_say(1, MD_NO_WRITE);
    return;
  }
  snprintf(inside, sizeof inside, "plate%s", strrchr(hud_plate_file(i), '.'));
  const char *paths[2] = { json, pic }, *names[2] = { "manifest.json", inside };
  md_export_path(md.info.name, to, sizeof to);
  if (s3_pack(to, paths, names, 2, why, sizeof why) == 0) md_exported(to);
  else md_say(1, "%s", why);
}
static void md_plate_delete(int i) {
  char path[1500], was[300];
  const int now = hud_plate_now();
  snprintf(was, sizeof was, "%s", hud_plate_file(now));
  hud_plate_path(i, 0, path, sizeof path), remove(path);
  hud_plate_path(i, 1, path, sizeof path), remove(path);
  hud_plates_scan(), md_thumbs_forget();
  hud_plate_use(now < 0 || now == i ? -1 : hud_plate_find(was));
}
static void md_plate_edit(int i) {
  md_look_now();
  md.mode = MD_EDIT_PLATE, md.focus = MB_PART, md.grab = md.tool = 0;
  md.pl.i = i, md.pl.part = 0, md.pl.dirty = 0;
  hud_plate_layout_of(i, &md.pl.lay);
}
static void md_plate_close(void) { /* (kept as it is on the way out: nothing to lose, nothing to ask) */
  if (md.pl.dirty && md_plate_write(md.pl.i, &md.info, &md.pl.lay) != 0) md_say(1, MD_NOT_KEPT);
  if (md.pl.dirty && hud_plate_now() == md.pl.i) hud_plate_use(md.pl.i);
  if (md.pl.dirty) md_thumbs_forget(), md_forget();
  md.mode = MD_LIST, md.focus = MB_EDIT, md.grab = 0;
}
/* the plate editor's plate on the screen, and a part's box there */
#define MDP_X 112.0f
#define MDP_Y 236.0f
#define MDP_W 800.0f
static void md_part_box(int p, float b[4]) {
  const float k = MDP_W / 204.0f, *a = HUD_PART_AREA[p], s = md.pl.lay.part[p].size;
  b[0] = MDP_X + (a[0] + md.pl.lay.part[p].x) * k, b[1] = MDP_Y + (a[1] + md.pl.lay.part[p].y) * k;
  b[2] = (a[2] - a[0]) * s * k, b[3] = (a[3] - a[1]) * s * k;
}
static void md_part_put(int p, float x, float y, float size) { /* (some of it always on the plate) */
  const float *a = HUD_PART_AREA[p];
  size = size < 0.4f ? 0.4f : size > 3.0f ? 3.0f : size;
  const float w = (a[2] - a[0]) * size, h = (a[3] - a[1]) * size;
  x = x < 10 - w - a[0] ? 10 - w - a[0] : x > 194 - a[0] ? 194 - a[0] : x;
  y = y < 6 - h - a[1] ? 6 - h - a[1] : y > 58 - a[1] ? 58 - a[1] : y;
  md.pl.lay.part[p].x = x, md.pl.lay.part[p].y = y, md.pl.lay.part[p].size = size;
  md.pl.dirty = 1;
}
static void md_part_size(int p, float size) { /* (its middle stays) */
  const float *a = HUD_PART_AREA[p], was = md.pl.lay.part[p].size;
  size = size < 0.4f ? 0.4f : size > 3.0f ? 3.0f : size;
  md_part_put(p, md.pl.lay.part[p].x - 0.5f * (a[2] - a[0]) * (size - was), md.pl.lay.part[p].y - 0.5f * (a[3] - a[1]) * (size - was), size);
}

/* ---- music packs ---- */

static void md_music_edit(int i) { md.mode = MD_EDIT_MUSIC, md.mu = i, md.listen = 0, md.focus = music_at(i)->n ? MB_ROW : MB_ADD, md.row[MD_SONGS] = md.top[MD_SONGS] = 0; }
/* used: every car in the garage gets it, or the arcade's music back; one car alone has METER & BGM */
static void md_music_use(menu_state *m, int i) {
  const int off = md_in_use(m, MD_MUSIC, i);
  if (!music_at(i)->n) md_say(1, "It has no song yet. EDIT adds them");
  else if (!m->n_own) md_say(1, "No car in your garage yet");
  else {
    for (int k = 0; k < m->n_own; ++k) m->music_car[m->own[k].maker][md_slot(&m->own[k])] = (short)(off ? 0 : music_key(music_at(i)->id));
    m->garage_changed = 1;
    md_say(0, off ? "Your cars have the arcade's music again" : "All your cars play it now. For one car alone: its METER & BGM screen");
    snd_menu(SND_START);
  }
}

/* ---- liveries ---- */

/* the editor's car: its middle on the screen, and the room it has */
#define MDL_X (md_x0() + 0.5f * md_work_w())
#define MDL_BIG (md.lv.side == LIV_FLAT && (md.tool == TOOL_MOVE || md.lv.layer < 0)) /* (the sheet, and no buttons of small steps under it) */
#define MDL_Y (MDL_BIG ? 382.0f : 352.0f)
#define MDL_W (md_work_w() - 16.0f)
#define MDL_H (MDL_BIG ? 348.0f : 288.0f)
#define MDL_ROWS 5 /* the pictures listed at once */
static const struct { const char *name; int rgb; } MD_FILL[] = {
  { "OWN PAINT", 0 }, { "WHITE", 0x1F4F4F4 }, { "SILVER", 0x1A9ADB2 }, { "GREY", 0x155585E }, { "BLACK", 0x1101114 }, { "RED", 0x1C4141C }, { "ORANGE", 0x1EE6A10 },
  { "YELLOW", 0x1F4C814 }, { "GREEN", 0x11E8A3C }, { "TEAL", 0x1109A9A }, { "BLUE", 0x11C48C0 }, { "NAVY", 0x114204A }, { "PURPLE", 0x16A2A9A }, { "PINK", 0x1EE5A9A },
};
#define MD_FILLS ((int)(sizeof MD_FILL / sizeof MD_FILL[0]))

static const cardb_color *md_car(const menu_state *m) { return color_of(md.lv.mk, md.lv.cr, md.lv.col, md.lv.own >= 0 ? m->ccolor[md.lv.mk][md_slot(&m->own[md.lv.own])] : 0); }
static void viewer_label(const char *in, char *out, size_t cap);
static const char *md_car_name(void) { /* (in the letters the screen has: TOYOTA as Toyota, RZ and GT-R as they are) */
  static char name[96];
  viewer_label(cardb_trim(&CARDB_CARS[md.lv.mk][md.lv.cr], md.lv.col), name, sizeof name);
  for (char *c = name; *c;) {
    size_t n = strspn(c, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    if (n > 3 && !(c[n] >= '0' && c[n] <= '9'))
      for (size_t k = 1; k < n; ++k) c[k] = (char)(c[k] + 32);
    for (c += n; *c && !(*c >= 'A' && *c <= 'Z'); ++c)
      while (*c >= '0' && *c <= '9' && c[1] >= 'A' && c[1] <= 'Z') ++c;
  }
  return name;
}
static const char *md_car_id(const menu_state *m) { return CARDB_PACKS[md_car(m)->pack]; }
static void md_lv_scan(const menu_state *m) { /* the car's liveries, for the list */
  livery l;
  md.lv.n = 0;
  for (int k = 1; k <= LIV_SLOTS; ++k)
    if (liv_read(md_car_id(m), k, &l)) {
      const int r = md.lv.n++;
      md.lv.slot[r] = (signed char)k, md.lv.locked[r] = (signed char)l.locked;
      snprintf(md.lv.name[r], sizeof md.lv.name[r], "%s", l.info.name), snprintf(md.lv.maker[r], sizeof md.lv.maker[r], "%s", l.info.maker);
    }
  md_select(MD_LIVERIES, md.row[MD_LIVERIES]);
}
static int md_lv_row(int slot) { /* its row, -1 none */
  for (int r = 0; r < md.lv.n; ++r)
    if (md.lv.slot[r] == slot) return r;
  return -1;
}
/* the car the tab is for: one of the garage's (own), or any model */
static void md_car_set(menu_state *m, int own, int mk, int cr, int col) {
  if (own >= 0 && own < m->n_own) mk = m->own[own].maker, cr = m->own[own].car, col = m->own[own].color, md.lv.used = m->own[own].used;
  else own = -1;
  if (mk < 0 || mk >= CARDB_ALL || cr < 0 || cr >= CARDB_NCARS[mk] || cardb_is_rival(mk, cr)) {
    if (mk >= 0) md_say(1, "The story rivals' cars wear no livery");
    if (md.lv.set) return;
    own = -1, mk = cr = col = 0;
  }
  md.lv.set = 1, md.lv.own = own, md.lv.mk = mk, md.lv.cr = cr, md.lv.col = col;
  md.shown = 0, md_lv_scan(m), md_forget();
}
static void md_car_keep(menu_state *m) { /* (the garage was sorted or changed: the same car found again) */
  int k = -1;
  if (md.lv.set && md.lv.own >= 0) {
    for (int i = 0; i < m->n_own; ++i)
      if (m->own[i].maker == md.lv.mk && m->own[i].car == md.lv.cr && m->own[i].used == md.lv.used) k = i;
  } else if (!md.lv.set) k = m->n_own ? (m->own_sel >= 0 && m->own_sel < m->n_own ? m->own_sel : 0) : -1;
  md_car_set(m, k, md.lv.mk, md.lv.cr, md.lv.col);
}
/* the cars a livery is for: the chosen one of the garage, else all of the model there */
static int md_lv_wears(const menu_state *m, int k) { return md.lv.own >= 0 ? k == md.lv.own : color_of(m->own[k].maker, m->own[k].car, m->own[k].color, 0)->pack == md_car(m)->pack; }
static int md_lv_in_use(const menu_state *m, int slot) {
  int n = 0, on = 0;
  for (int k = 0; k < m->n_own; ++k)
    if (md_lv_wears(m, k)) ++n, on += m->livery[m->own[k].maker][md_slot(&m->own[k])] == slot;
  return n && on == n;
}
static void md_lv_use(menu_state *m, int slot) {
  const int off = md_lv_in_use(m, slot);
  int n = 0;
  for (int k = 0; k < m->n_own; ++k)
    if (md_lv_wears(m, k)) ++n, m->livery[m->own[k].maker][md_slot(&m->own[k])] = (unsigned char)(off ? 0 : slot);
  if (!n) md_say(1, "This car is not in your garage yet");
  else m->garage_changed = 1, md_say(0, off ? "Taken off" : "Your car wears it now"), snd_menu(SND_START);
}

static void md_lv_touched(int undo) { /* before a change: undo keeps what was */
  if (undo) {
    if (md.lv.n_undo == MD_UNDO) memmove(md.lv.undo, md.lv.undo + 1, sizeof md.lv.undo[0] * (MD_UNDO - 1)), --md.lv.n_undo;
    md.lv.undo[md.lv.n_undo++] = md.lv.l;
  }
  md.lv.bake = md.lv.dirty = 1, md.lv.rest = 0;
}
static void md_lv_edit(const menu_state *m, int slot) {
  if (!liv_read(md_car_id(m), slot, &md.lv.l) || md.lv.l.locked) return;
  const int bad = liv_edit_open(app_car_file(md_car(m)->pack), md_car_id(m), slot, &md.lv.l);
  if (bad < 0) {
    md_say(1, "This car's paint cannot be edited");
    return;
  }
  md.mode = MD_EDIT_LIVERY, md.focus = md.lv.l.n ? MB_TOOL : MB_PICTURE, md.grab = md.tool = md.lv.colors = 0, md.msg_t = 0;
  snprintf(md.lv.id, sizeof md.lv.id, "%s", md_car_id(m));
  md.lv.editing = slot, md.lv.layer = md.lv.l.n && md.lv.l.layer[md.lv.l.n - 1].side == LIV_FLAT ? -1 : md.lv.l.n - 1, md.lv.n_undo = md.lv.dirty = 0, md.lv.bake = 2 * bad, md.lv.zoom = 1;
  md.lv.side = LIV_LEFT, md.lv.yaw = 40.0f, md.lv.pitch = 18.0f, md.lv.ltop = 0;
}
static void md_lv_new(menu_state *m) {
  const int k = liv_free_slot(md_car_id(m));
  livery l = { 0 };
  snprintf(l.info.name, sizeof l.info.name, "Livery %d", k);
  if (!k) md_say(1, "All %d places of this car are taken: delete a livery first", LIV_SLOTS);
  else if (liv_write(md_car_id(m), k, &l) != 0) md_say(1, MD_NO_WRITE);
  else liv_changed(), md_lv_scan(m), md_select(MD_LIVERIES, md_lv_row(k)), md_forget(), md_lv_edit(m, k), snd_menu(SND_SELECT);
}
static int md_lv_keep(void) { /* the manifest as it is now (the page is made when the editor closes) */
  if (!md.lv.dirty || liv_write(md.lv.id, md.lv.editing, &md.lv.l) == 0) return 0;
  md_say(1, MD_NOT_KEPT);
  return -1;
}
static void md_lv_close(menu_state *m) {
  const int touched = md.lv.dirty || !md.lv.l.n;
  if (md_lv_keep() == 0 && touched && liv_edit_save(&md.lv.l) != 0) md_say(1, MD_NOT_KEPT);
  liv_edit_close(), liv_changed();
  md.mode = MD_LIST, md.focus = MB_USE, md.grab = 0, md.msg_t = md.msg_bad ? md.msg_t : 0;
  md_lv_scan(m), md_forget();
}
static void md_lv_export(const menu_state *m) {
  char to[1300], why[96];
  livery l;
  const int slot = md.lv.slot[md.row[MD_LIVERIES]];
  if (!liv_read(md_car_id(m), slot, &l)) return;
  md_export_path(l.info.name[0] ? l.info.name : "livery", to, sizeof to);
  if (liv_export(md_car_id(m), slot, to, why, sizeof why) == 0) md_exported(to);
  else md_say(1, "%s", why);
}
/* the car's page to paint on: its lines, and its paint beside them: new files each time, as the last ones may have been painted on */
static void md_lv_template(const menu_state *m) {
  char name[64], file[80], a[1300], b[1300];
  snprintf(name, sizeof name, "%s_template", md_car_id(m)), md_free_name(s3_exports(), name, ".png", file, sizeof file), snprintf(a, sizeof a, "%s/%s", s3_exports(), file);
  snprintf(name, sizeof name, "%s_paint", md_car_id(m)), md_free_name(s3_exports(), name, ".png", file, sizeof file), snprintf(b, sizeof b, "%s/%s", s3_exports(), file);
  if (liv_template(app_car_file(md_car(m)->pack), app_paint_page(md_car(m)->pack, md_car(m)->paint), a, b) != 0) md_say(1, "The template cannot be written");
  else {
    snprintf(md.out, sizeof md.out, "%s", a), snprintf(md.out2, sizeof md.out2, "%s", b);
    md_say(0, "Saved in mods/exports: the template, and the paint to put under it"), snd_menu(SND_START);
  }
}

/* the editor's view: how much of the side a point of the screen is, and what is in the middle */
static float md_lv_map(float mid[2]) {
  float lo[2], hi[2];
  liv_side_box(md.lv.side < LIV_FLAT ? md.lv.side : LIV_FLAT, lo, hi);
  const float k = fmaxf((hi[0] - lo[0]) / MDL_W, (hi[1] - lo[1]) / MDL_H) / md.lv.zoom;
  for (int i = 0; i < 2; ++i) { /* (no further than its edges) */
    const float half = 0.5f * (i ? MDL_H : MDL_W) * k;
    mid[i] = hi[i] - lo[i] <= 2.0f * half ? 0.5f * (lo[i] + hi[i]) : fminf(fmaxf(md.lv.mid[i], lo[i] + half), hi[i] - half);
  }
  return k;
}
static liv_layer *md_layer(void) { return md.lv.layer >= 0 && md.lv.layer < md.lv.l.n ? &md.lv.l.layer[md.lv.layer] : NULL; }
/* 1 a picture that can be taken hold of in this view: its side's, or any side's on the sheet. (A painted page covers the whole car and stays where it is) */
static int md_layer_here(const liv_layer *l) { return l->side < LIV_FLAT && (md.lv.side == LIV_FLAT || l->side == md.lv.side); }
static void md_layer_mid(const liv_layer *l, float p[2], float m[4]) { /* its middle, as the view has it, and how its right and up run there */
  float at[2] = { md.lv.at[0], md.lv.at[1] }, q[2];
  m[0] = m[3] = 1, m[1] = m[2] = 0, p[0] = l->x, p[1] = l->y;
  if (md.lv.side != LIV_FLAT) return;
  if (l == md_layer() && liv_from_sheet(at, q, m) == l->side && hypotf(q[0] - l->x, q[1] - l->y) < 0.02f) p[0] = at[0], p[1] = at[1]; /* (a mirror and the door behind it: where it was put) */
  else liv_to_sheet(l->side, l->x, l->y, p, m);
}
/* a layer's corners on the screen, clockwise from the top left */
static void md_layer_box(const liv_layer *l, float q[8]) {
  float mid[2], p[2], m[4], aspect;
  const float k = md_lv_map(mid), c = cosf(l->turn * DEG), s = sinf(l->turn * DEG);
  liv_pic(l->pic, &aspect), md_layer_mid(l, p, m);
  static const float C[4][2] = { { -0.5f, 0.5f }, { 0.5f, 0.5f }, { 0.5f, -0.5f }, { -0.5f, -0.5f } };
  for (int i = 0; i < 4; ++i) {
    const float x = C[i][0] * l->w, y = C[i][1] * l->w * aspect, r = c * x - s * y, u = s * x + c * y;
    q[2 * i] = MDL_X + (p[0] + m[0] * r + m[1] * u - mid[0]) / k, q[2 * i + 1] = MDL_Y - (p[1] + m[2] * r + m[3] * u - mid[1]) / k;
  }
}
static int md_layer_at(float x, float y) { /* the topmost in the view there, -1 none */
  for (int i = md.lv.l.n - 1; i >= 0; --i) {
    float q[8];
    int in = 1;
    if (!md_layer_here(&md.lv.l.layer[i])) continue;
    md_layer_box(&md.lv.l.layer[i], q);
    for (int k = 0; k < 4; ++k) {
      const float *a = q + 2 * k, *b = q + 2 * ((k + 1) % 4);
      in &= (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]) >= 0;
    }
    if (in) return i;
  }
  return -1;
}
/* what a picture (its corners q, clockwise from the top left) or a plate's part is held by: the four corners for its size, and the knob over it for its turn
 * (none: knob 0), x and y each. Off a small one they stand away from its middle, which moves it; off one larger than view (left, top, right, bottom) they
 * are at the edge. Returns how many, 0 when its middle is not in view */
static float md_reach(void) { return hud_style() == HUD_STYLE_TOUCH ? 32.0f : 15.0f; } /* (how far off a press still counts: a thumb's, a pointer's) */
static int md_handles(const float q[8], int knob, const float view[4], float h[5][2]) {
  const float c[2] = { 0.25f * (q[0] + q[2] + q[4] + q[6]), 0.25f * (q[1] + q[3] + q[5] + q[7]) }, least = md_reach() + 22.0f;
  if (c[0] < view[0] || c[1] < view[1] || c[0] > view[2] || c[1] > view[3]) return 0;
  const float up[2] = { 0.5f * (q[0] + q[2]) - c[0], 0.5f * (q[1] + q[3]) - c[1] }, tall = fmaxf(hypotf(up[0], up[1]), 0.01f);
  for (int i = 0; i < 4 + knob; ++i)
    for (int way = 1; way >= -1; way -= 2) { /* (the knob: under it when there is no room over it) */
      const float far = (tall + md_reach() + 14.0f) / tall * (float)way;
      float d[2] = { i < 4 ? q[2 * i] - c[0] : up[0] * far, i < 4 ? q[2 * i + 1] - c[1] : up[1] * far }, len = hypotf(d[0], d[1]), t = 1;
      if (len < least) t = least / fmaxf(len, 0.01f);
      for (int j = 0; j < 2; ++j) {
        const float room = d[j] > 0 ? view[2 + j] - 9.0f - c[j] : c[j] - view[j] - 9.0f;
        if (fabsf(d[j]) * t > room) t = fmaxf(room, 0) / fabsf(d[j]);
      }
      h[i][0] = c[0] + d[0] * t, h[i][1] = c[1] + d[1] * t;
      if (i < 4 || len * t >= least) break;
    }
  return 4 + knob;
}
static int md_handle_at(float h[5][2], int n, float x, float y) { /* the nearest, -1 none near enough */
  float least = md_reach();
  int at = -1;
  for (int i = 0; i < n; ++i)
    if (hypotf(x - h[i][0], y - h[i][1]) < least) least = hypotf(x - h[i][0], y - h[i][1]), at = i;
  return at;
}
static int md_lv_handles(float h[5][2]) { /* the chosen picture's */
  const liv_layer *l = md_layer();
  const float view[4] = { MDL_X - 0.5f * MDL_W, MDL_Y - 0.5f * MDL_H, MDL_X + 0.5f * MDL_W, MDL_Y + 0.5f * MDL_H };
  float q[8];
  if (!l || !md_layer_here(l)) return 0;
  md_layer_box(l, q);
  return md_handles(q, 1, view, h);
}
static int md_pl_handles(float h[5][2]) { /* and the chosen part's (it cannot be turned) */
  static const float ALL[4] = { -1000, -1000, 2024, 2024 };
  float b[4];
  md_part_box(md.pl.part, b);
  const float q[8] = { b[0], b[1], b[0] + b[2], b[1], b[0] + b[2], b[1] + b[3], b[0], b[1] + b[3] };
  return md_handles(q, 0, ALL, h);
}
static void md_lv_put(float x, float y, float w, float turn) { /* (its middle on the car, not too small to find again) */
  liv_layer *l = md_layer();
  float lo[2], hi[2];
  if (!l || l->side == LIV_FLAT) return;
  liv_side_box(l->side, lo, hi);
  const float wide = hi[0] - lo[0];
  l->x = fminf(fmaxf(x, lo[0]), hi[0]), l->y = fminf(fmaxf(y, lo[1]), hi[1]);
  l->w = fminf(fmaxf(w, 0.02f * wide), 4.0f * wide);
  l->turn = turn > 180.0f ? turn - 360.0f : turn < -180.0f ? turn + 360.0f : turn;
}
/* the chosen picture moved on, in the view's own measure. On the sheet it goes to the side whose panel is nearest to it then */
static void md_lv_move(float dx, float dy) {
  liv_layer *l = md_layer();
  float p[2], q[2], m[4], on[2] = { md.lv.at[0], md.lv.at[1] };
  if (!l || !md_layer_here(l)) return;
  if (md.lv.side != LIV_FLAT) {
    md_lv_put(l->x + dx, l->y + dy, l->w, l->turn);
    return;
  }
  md_layer_mid(l, p, m), liv_from_sheet(on, q, m);
  if (hypotf(on[0] - p[0], on[1] - p[1]) > 1e-4f) md.lv.at[0] = p[0], md.lv.at[1] = p[1]; /* (`at` is another one's; its own may lie between two panels) */
  on[0] = md.lv.at[0] = fminf(fmaxf(md.lv.at[0] + dx, 0), 1), on[1] = md.lv.at[1] = fminf(fmaxf(md.lv.at[1] + dy, 0), 1);
  l->side = liv_from_sheet(on, q, m);
  md_lv_put(q[0], q[1], l->w, l->turn);
}
/* the sheet closer or further off, what is at x, y staying there */
static void md_lv_zoom(float by, float x, float y) {
  float mid[2];
  const float k = md_lv_map(mid), px = mid[0] + (x - MDL_X) * k, py = mid[1] - (y - MDL_Y) * k;
  md.lv.zoom = fminf(fmaxf(md.lv.zoom * by, 1.0f), 8.0f);
  const float to = md_lv_map(mid);
  md.lv.mid[0] = px - (x - MDL_X) * to, md.lv.mid[1] = py + (y - MDL_Y) * to, md_lv_map(md.lv.mid);
}
static void md_lv_pan(float x, float y) { /* the sheet goes with the pointer */
  float mid[2];
  const float k = md_lv_map(mid);
  md.lv.mid[0] = mid[0] - k * x, md.lv.mid[1] = mid[1] + k * y;
}
static void md_lv_show(void) { /* the sheet moved on so far that the chosen picture is in view */
  const liv_layer *l = md_layer();
  float mid[2], p[2], m[4];
  if (!l || md.lv.side != LIV_FLAT || l->side == LIV_FLAT) return;
  const float k = md_lv_map(mid);
  md_layer_mid(l, p, m);
  for (int i = 0; i < 2; ++i) {
    const float room = 0.35f * (i ? MDL_H : MDL_W) * k;
    md.lv.mid[i] = fminf(fmaxf(mid[i], p[i] - room), p[i] + room);
  }
}
static void md_lv_select(int i) {
  float p[2], m[4];
  md.lv.layer = i, md.grab = 0;
  if (md_layer() && md_layer()->side < LIV_FLAT) md_layer_mid(md_layer(), p, m), memcpy(md.lv.at, p, sizeof p);
  md.lv.colors = 0;
  if (i >= 0 && i < md.lv.l.n && md.lv.side < LIV_FLAT && md.lv.side != md.lv.l.layer[i].side) md.lv.side = md.lv.l.layer[i].side, md.lv.zoom = 1;
  if (i >= 0 && i < md.lv.l.n && md.lv.l.layer[i].side == LIV_FLAT) md.tool = TOOL_SEEN;
  const int k = md.lv.l.n - 1 - i; /* (the topmost is the list's first) */
  if (k < md.lv.ltop) md.lv.ltop = k;
  if (k >= md.lv.ltop + MDL_ROWS) md.lv.ltop = k - MDL_ROWS + 1;
  md.lv.ltop = md.lv.ltop < 0 ? 0 : md.lv.ltop;
  md_lv_show();
}
static void md_lv_side(int side) {
  const liv_layer *l = md_layer();
  if (side == LIV_FLAT && md.lv.side == LIV_FLAT) { /* (again: closer, round the picture chosen) */
    md.lv.zoom = md.lv.zoom > 7.9f ? 1 : fminf(md.lv.zoom * 2.0f, 8.0f);
    float m[4];
    if (l && l->side < LIV_FLAT) md_layer_mid(l, md.lv.mid, m);
    else if (md.lv.zoom < 2.1f) md.lv.mid[0] = md.lv.mid[1] = 0.5f;
  } else md.lv.zoom = 1;
  if (side == LIV_FLAT && md.lv.side != LIV_FLAT) { /* (first: as close as the body's large panels are all in it) */
    float lo[2], hi[2];
    liv_sheet_body(lo, hi), md.lv.side = side;
    if (hi[0] > lo[0]) md.lv.zoom = fminf(fmaxf(0.95f / (fminf(MDL_W, MDL_H) * fmaxf((hi[0] - lo[0]) / MDL_W, (hi[1] - lo[1]) / MDL_H)), 1), 8);
    for (int i = 0; i < 2; ++i) md.lv.mid[i] = 0.5f * (lo[i] + hi[i]);
  }
  md.lv.side = side, md.grab = 0;
}
static void md_lv_picture(const char *path) { /* a new layer: on the side seen, a third of it wide */
  char pic[24];
  float aspect, lo[2], hi[2], m[4], at[2] = { 0, 0 };
  if (md.lv.l.n >= LIV_LAYERS) {
    md_say(1, "A livery has %d pictures at most", LIV_LAYERS);
    return;
  }
  if (liv_add_picture(md.lv.id, md.lv.editing, path, pic) != 0) {
    md_say(1, MD_NO_PICTURE, s3_base(path));
    return;
  }
  if (md.lv.side > LIV_FLAT) md_lv_side(LIV_LEFT);
  md_lv_touched(1);
  liv_pic(pic, &aspect);
  int side = md.lv.side;
  const int near = side == LIV_FLAT && md.lv.zoom > 2.5f; /* (on the sheet: the panel in the middle of the view, or the left side when most of them are in it) */
  if (near) md_lv_map(lo), side = liv_from_sheet(lo, at, m);
  else if (side == LIV_FLAT) side = LIV_LEFT;
  liv_side_box(side, lo, hi);
  const float w = (hi[0] - lo[0]) / 3.0f, h = (hi[1] - lo[1]) * 0.6f;
  liv_layer *l = &md.lv.l.layer[md.lv.l.n++];
  memset(l, 0, sizeof *l);
  l->side = side, l->alpha = 1, l->x = near ? at[0] : 0.5f * (lo[0] + hi[0]), l->y = near ? at[1] : 0.5f * (lo[1] + hi[1]), l->w = w * aspect > h ? h / aspect : w;
  snprintf(l->pic, sizeof l->pic, "%s", pic);
  md_lv_select(md.lv.l.n - 1);
  md.tool = TOOL_MOVE, md.focus = MB_TOOL + md.tool, snd_menu(SND_SELECT);
}
/* a painted template: a livery of its own, the picture over the whole car */
static void md_lv_import(menu_state *m, const char *path) {
  const int k = liv_free_slot(md_car_id(m));
  livery l = { 0 };
  char pic[24], base[S3_TEXT(32)];
  s3_title(path, base, sizeof base);
  if (!k) {
    md_say(1, "All %d places of this car are taken: delete a livery first", LIV_SLOTS);
    return;
  }
  if (liv_add_picture(md_car_id(m), k, path, pic) != 0) {
    s3_remove(liv_dir(md_car_id(m), k)); /* (made just now: nothing else is in it) */
    md_say(1, MD_NO_PICTURE, s3_base(path));
    return;
  }
  snprintf(l.info.name, sizeof l.info.name, "%s", base), s3_clean(l.info.name, sizeof l.info.name);
  l.n = 1, l.layer[0] = (liv_layer){ .side = LIV_FLAT, .w = 1, .alpha = 1 };
  snprintf(l.layer[0].pic, sizeof l.layer[0].pic, "%s", pic);
  int bad = liv_write(md_car_id(m), k, &l) != 0 || liv_edit_open(app_car_file(md_car(m)->pack), md_car_id(m), k, &l) < 0;
  float aspect = 1;
  if (!bad) liv_pic(pic, &aspect), bad = liv_edit_save(&l) != 0;
  const int fits = fabsf(aspect - 1.0f) < 0.01f;
  liv_edit_close();
  liv_changed(), md_lv_scan(m), md_select(MD_LIVERIES, md_lv_row(k)), md_forget();
  if (bad) md_say(1, MD_NO_WRITE);
  else if (!fits) md_say(1, "Added, but the picture is not square as the template is: it will not fit the car");
  else md_say(0, "Added: %s", l.info.name), snd_menu(SND_SELECT);
  md.focus = MB_USE;
}
/* a .f3mod's: into the first free slot of its car, which the tab then shows */
static void md_lv_s3mod(menu_state *m, const char *path, const s3_info *info) {
  char why[96], dir[1300];
  int pack = 0, mk = -1, cr = 0;
  while (pack < CARDB_NPACKS && strcmp(CARDB_PACKS[pack], info->car)) ++pack;
  for (int a = 0; pack < CARDB_NPACKS && a < CARDB_ALL && mk < 0; ++a)
    for (int c = 0; c < CARDB_NCARS[a] && mk < 0; ++c)
      if (!cardb_is_rival(a, c) && CARDB_CARS[a][c].colors[0].pack == pack) mk = a, cr = c;
  const int k = mk >= 0 ? liv_free_slot(info->car) : 0;
  if (!k) {
    md_say(1, "%s: %s", s3_base(path), mk < 0 ? "For a car this game does not have" : "All places of its car are taken: delete a livery first");
    return;
  }
  snprintf(dir, sizeof dir, "%s", liv_dir(info->car, k));
  s3_mkdirs(liv_dir(info->car, 0));
  livery l;
  if (s3_unpack(path, dir, why, sizeof why) != 0) md_say(1, "%s: %s", s3_base(path), why);
  else if (!liv_read(info->car, k, &l) || liv_check(dir, &l) != 0) s3_remove(dir), md_say(1, "%s: Damaged, or changed after its maker sealed it", s3_base(path));
  else {
    int own = -1;
    for (int i = 0; i < m->n_own; ++i)
      if (own < 0 && color_of(m->own[i].maker, m->own[i].car, m->own[i].color, 0)->pack == pack) own = i;
    if (md_car(m)->pack == pack) md_lv_scan(m), md_forget();
    else md_car_set(m, own, mk, cr, 0);
    liv_changed();
    md.tab = MD_LIVERIES, md_select(MD_LIVERIES, md_lv_row(k)), md.focus = MB_USE;
    md_say(0, l.info.name[0] ? "Added: %s, livery for the %s" : "Added%s: a livery for the %s", l.info.name, md_car_name()), snd_menu(SND_SELECT);
  }
}
/* the car seen from yaw, pitch (or a side's axes), k units a point, its place (r, u, e) at the screen's x, y */
static void md_view(menu_scene *s, const float a[3][3], const float at[3], float k, float x, float y) {
  s->fov_x = 5.0f * DEG; /* (from far off: nearly flat, so what lies on the car is where the pointer put it) */
  const float d = 512.0f * k / tanf(2.5f * DEG);
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) s->cars[0].model[4 * j + i] = a[i][j];
    s->eye[i] = s->at[i] = a[i][0] * at[0] + a[i][1] * at[1] + a[i][2] * at[2];
  }
  s->cars[0].model[15] = 1;
  s->eye[0] = s->at[0] -= (x - 512.0f) * k, s->eye[1] = s->at[1] += (y - 384.0f) * k, s->eye[2] += d;
}
static void md_turned(float yaw, float pitch, float a[3][3]) {
  const float cy = cosf(yaw * DEG), sy = sinf(yaw * DEG), cp = cosf(pitch * DEG), sp = sinf(pitch * DEG);
  const float r[3] = { cy, 0, -sy }, e[3] = { sy * cp, sp, cy * cp };
  memcpy(a[0], r, sizeof r), memcpy(a[2], e, sizeof e);
  a[1][0] = e[1] * r[2] - e[2] * r[1], a[1][1] = e[2] * r[0] - e[0] * r[2], a[1][2] = e[0] * r[1] - e[1] * r[0];
}
static int mods_scene3d(const menu_state *m, menu_scene *s) {
  const int edit = md.mode == MD_EDIT_LIVERY;
  if (!md.lv.set || (!edit && (md.mode != MD_LIST || md.tab != MD_LIVERIES))) return 0;
  const cardb_color *c = md_car(m);
  menu_car *mc = &s->cars[0];
  if (!edit && md.lv.own >= 0 && md.lv.own < m->n_own) own_wear(m, &m->own[md.lv.own], mc);
  mc->pack = c->pack, mc->paint = c->paint;
  s->n = 1;
  float a[3][3];
  if (edit) {
    static const float MID[3];
    const float *b = liv_box(), at[3] = { 0.5f * (b[0] + b[3]), 0.5f * (b[1] + b[4]), 0.5f * (b[2] + b[5]) };
    float mid[2];
    mc->livery = LIV_EDIT;
    if (md.lv.side == LIV_FLAT) { /* (the page is drawn, not the car: it stays out of sight, and its paint is made) */
      md_turned(0, 0, a), md_view(s, (const float(*)[3])a, MID, 0.1f, 9000.0f, 0);
      return 1;
    }
    if (md.lv.side < LIV_FLAT) liv_axes(md.lv.side, a[0], a[1], a[2]);
    else md_turned(md.lv.yaw, md.lv.pitch, a);
    md_view(s, (const float(*)[3])a, at, md.lv.side < LIV_FLAT ? md_lv_map(mid) : fmaxf(50.0f / MDL_W, fmaxf(b[4] - b[1] + 11.0f, 22.0f) / MDL_H), MDL_X, MDL_Y);
    return 1;
  }
  const float w = md_x1() - md_right();
  const int row = md.row[MD_LIVERIES];
  if (md_new_row()) md.shown = 0;
  else if (md.still >= 6 || !md.shown) md.shown = md.lv.slot[row]; /* (a list run through keeps the car as it is: each livery is a large picture to read) */
  mc->livery = md.shown;
  md_turned((float)(m->t % 1440) * 0.25f + 40.0f, 14.0f, a);
  const float tall = fmaxf(app_car_tall(c->pack) / 15.0f, 1.0f); /* (a van goes further off: it stays under the bar and in its row) */
  const float mid[3] = { 0, 4.0f + 7.5f * (tall - 1.0f), 0 };
  md_view(s, (const float(*)[3])a, mid, (md_new_row() ? 60.0f : 54.0f) / w * tall, md_right() + 0.5f * w, md_new_row() ? 262.0f : 296.0f);
  /* and in each row a small one with its livery, as the garage's tiles are drawn */
  md_turned(40.0f, 14.0f, a);
  for (int i = md.top[MD_LIVERIES]; i < md.lv.n && i < md.top[MD_LIVERIES] + md_shown(MD_LIVERIES) && s->n < MENU_MAX_CARS; ++i) {
    menu_car *o = &s->cars[s->n++];
    *o = s->cars[0];
    o->cp = 1, o->livery = md.lv.slot[i];
    o->cp_x = (md_x0() + 70.0f) / 1.6f, o->cp_y = (md_row_y(MD_LIVERIES) + md_row_step(MD_LIVERIES) * (float)(i - md.top[MD_LIVERIES]) + 46.0f) / 1.6f;
    for (int e = 0; e < 3; ++e)
      for (int j = 0; j < 3; ++j) o->model[4 * j + e] = 2.75f / tall * a[e][j];
  }
  return 1;
}
static void md_car_back(menu_state *m) {
  go(m, MENU_MODS);
  md.mode = MD_LIST, md.tab = MD_LIVERIES, md.focus = MB_CAR;
  md_car_keep(m);
}
static void md_car_picked(menu_state *m, int own, int maker, int car, int color) {
  md_car_back(m), md_car_set(m, own, maker, car, color);
  if (md.lv.own >= 0) md_select(MD_LIVERIES, md_lv_row(m->livery[md.lv.mk][md_slot(&m->own[md.lv.own])])); /* (on the one it wears) */
}

/* ---- files coming in ---- */

/* a .f3mod of any type: into its place, its tab shown */
static void md_import_s3mod(menu_state *m, const char *path) {
  char why[96] = "", dir[1200], file[1400], pic[40];
  char *json = s3_peek(path, why, sizeof why);
  if (!json) {
    md_say(1, "%s: %s", s3_base(path), why);
    return;
  }
  s3_info info;
  float format = 0;
  s3_info_read(json, &info);
  s3_json_num(json, "s3mod", &format);
  if (info.type < 0 || format > 1.0f) {
    md_say(1, "%s: %s", s3_base(path), format > 1.0f ? "Made by a newer version of the game" : "Not a livery, name plate or music pack");
  } else if (info.type == S3_PLATE) {
    snprintf(dir, sizeof dir, "%s/.incoming", s3_dir());
    s3_remove(dir);
    int ok = 0;
    if (s3_unpack(path, dir, why, sizeof why) != 0) md_say(1, "%s: %s", s3_base(path), why);
    else if (!s3_json_str(json, "picture", pic, sizeof pic) || strchr(pic, '/') || strchr(pic, '\\') || !strrchr(pic, '.')) md_say(1, "%s: It has no picture", s3_base(path));
    else {
      size_t n = 0;
      snprintf(file, sizeof file, "%s/%s", dir, pic);
      uint8_t *b = s3_read(file, &n, 64u << 20);
      const char *ext = s3_ends(pic, ".png") ? ".png" : ".jpg";
      ok = b && md_plate_add(info.name, ext, b, n, json) >= 0;
      free(b);
      if (!ok) md_say(1, "%s: Its picture cannot be used", s3_base(path));
    }
    s3_remove(dir);
    if (ok) md.tab = MD_PLATES, md.focus = MB_USE, md_say(0, "Added: %s, a name plate", info.name[0] ? info.name : hud_plate_file(md.row[MD_PLATES] - 1)), snd_menu(SND_SELECT);
  }
  if (info.type == S3_LIVERY && format <= 1.0f) md_lv_s3mod(m, path, &info);
  if (info.type == S3_MUSIC && format <= 1.0f) {
    const int i = music_new(info.name[0] ? info.name : "Music"); /* (a folder of its own, then the file in its place) */
    char id[56] = "";
    if (i >= 0) snprintf(id, sizeof id, "%s", music_at(i)->id), snprintf(dir, sizeof dir, "%s", music_dir(i)), s3_remove(dir);
    if (i < 0) md_say(1, MD_NO_WRITE);
    else if (s3_unpack(path, dir, why, sizeof why) != 0) md_say(1, "%s: %s", s3_base(path), why);
    music_scan();
    const int at = i >= 0 ? music_find(id) : -1;
    if (at >= 0 && !music_at(at)->n) s3_remove(dir), music_scan(), md_say(1, "%s: It has no song that plays here (.ogg)", s3_base(path));
    else if (at >= 0) md.tab = MD_MUSIC, md_select(MD_MUSIC, at), md_forget(), md.focus = MB_USE, md_say(0, "Added: %s, a music pack", info.name[0] ? info.name : id), snd_menu(SND_SELECT);
  }
  free(json);
}
static int md_is_picture(const char *path) { return s3_ends(path, ".png") || s3_ends(path, ".jpg") || s3_ends(path, ".jpeg"); }

static void md_said(int bad, const char *s) { /* (of one song after another: what went wrong stays to be read) */
  if (bad || !md.msg_t || !md.msg_bad) md_say(bad, "%s", s);
}
static void md_songs_to(int row) { /* the list from there on: the first song on its way, whose bar fills */
  const int most = md_lines(MD_SONGS) - md_shown(MD_SONGS);
  md.top[MD_SONGS] = most < 0 ? 0 : row < most ? row : most;
}
/* a song for a pack: whatever is on the screen by now, its editor shows it */
static void md_song(const menu_state *m, int i, const char *path) {
  char said[300] = "Its music pack is gone";
  const int r = i < 0 ? -1 : music_add(i, path, said, sizeof said), seen = m->screen == MENU_MODS && md.mode == MD_EDIT_MUSIC && md.mu == i;
  if (!r) snprintf(said, sizeof said, "Added: %s", music_at(i)->song[music_at(i)->n - 1].title);
  if (r <= 0) md_said(r < 0, said);
  if (seen && !r) md_select(MD_SONGS, music_at(i)->n - 1), md.listen = 0;
  if (seen && r > 0) md_songs_to(music_at(i)->n);
}

/* a file came in: md.want_for is the button that asked for it (MB_IMPORT too for one let go over the window) */
static void md_file(menu_state *m, const char *path) {
  size_t n = 0;
  if (s3_is_mod(path) && md.mode == MD_LIST) {
    md_import_s3mod(m, path);
  } else if (md.sure || md.card) {
    return;
  } else if (md.mode == MD_EDIT_PLATE && md_is_picture(path)) {
    uint8_t *b = s3_read(path, &n, 64u << 20);
    int w, h;
    unsigned char *px = hud_picture(b, n, &w, &h);
    size_t pn = 0;
    /* (the plate's file keeps its name: written as what that says) */
    const int same = px && s3_ends(hud_plate_file(md.pl.i), ".png") == s3_ends(path, ".png");
    uint8_t *png = px && !same && s3_ends(hud_plate_file(md.pl.i), ".png") ? s3_png(px, w, h, 0, &pn) : NULL;
    char to[1500];
    hud_plate_path(md.pl.i, 0, to, sizeof to);
    if (!px) md_say(1, MD_NO_PICTURE, s3_base(path));
    else if (s3_write(to, png ? png : b, png ? pn : n) != 0) md_say(1, MD_NO_WRITE);
    else {
      if (md.pic) glDeleteTextures(1, &md.pic);
      md.pic = hud_picture_tex(px, w, h), md.pl.dirty = 1;
      snd_menu(SND_SELECT);
    }
    free(px), free(png), free(b);
  } else if (md.mode == MD_EDIT_LIVERY && md_is_picture(path)) {
    md_lv_picture(path);
  } else if (md.mode == MD_LIST && (md.want_for == MB_IMPORT || !md_new_row() || md.tab == MD_MUSIC)) { /* (a picture or a song is no import: it goes in where something is made) */
    md_say(1, md_is_picture(path) ? "IMPORT takes .f3mod files. A picture goes in under NEW LIVERY or NEW NAME PLATE, or in an editor" : "IMPORT takes .f3mod files. Songs go in under EDIT, in a music pack");
  } else if (md.tab == MD_LIVERIES && md_is_picture(path)) {
    md_lv_import(m, path);
  } else if (md.tab == MD_PLATES && md_is_picture(path)) {
    uint8_t *b = s3_read(path, &n, 64u << 20);
    const char *name = s3_base(path), *ext = s3_ends(path, ".png") ? ".png" : ".jpg";
    char base[80];
    snprintf(base, sizeof base, "%.*s", (int)(strrchr(name, '.') - name), name);
    if (!b || md_plate_add(base, ext, b, n, NULL) < 0) md_say(1, MD_NO_PICTURE, name);
    else md_plate_edit(md.row[MD_PLATES] - 1), snd_menu(SND_SELECT); /* (to where its parts go) */
    free(b);
  } else if (md.mode == MD_EDIT_MUSIC && md_is_picture(path)) {
    uint8_t *b = s3_read(path, &n, 64u << 20);
    if (!b || music_set_cover(md.mu, b, n) != 0) md_say(1, MD_NO_PICTURE, s3_base(path));
    else snd_menu(SND_SELECT);
    free(b);
  } else if (md.mode == MD_EDIT_MUSIC) {
    md_song(m, md.mu, path);
  } else md_say(1, "%s does not go here", s3_base(path));
}
static int md_file_list; /* (the platform has no window to choose a file in) */
static const char *md_files_dir(void) {
  static char p[1200];
  snprintf(p, sizeof p, "%s/files", s3_dir());
  return p;
}
static int md_by_name(const void *a, const void *b) { return strcasecmp(a, b); }
static void md_ask_file(int why, const char *kinds) {
  md.want_for = why;
  if (!md_file_list) {
    md.want = kinds;
    return;
  }
  md.files.on = 1, md.files.n = md.files.top = 0;
  s3_mkdirs(md_files_dir());
  if (!md.files.name) md.files.name = malloc(sizeof *md.files.name * MD_FILES);
  DIR *d = md.files.name ? opendir(md_files_dir()) : NULL;
  /* shortcut: 256 files are shown; more than that in one folder needs a longer list */
  for (struct dirent *e; d && md.files.n < MD_FILES && (e = readdir(d));) {
    int fits = 0;
    for (const char *k = kinds; (k = strchr(k, '.')); ++k) {
      char end[8];
      fits |= sscanf(k, "%7[^ ]", end) == 1 && s3_ends(e->d_name, end);
    }
    if (fits && e->d_name[0] != '.' && strlen(e->d_name) < sizeof *md.files.name) strcpy(md.files.name[md.files.n++], e->d_name);
  }
  if (d) closedir(d);
  if (md.files.n) qsort(md.files.name, (size_t)md.files.n, sizeof *md.files.name, md_by_name);
  md.focus = md.files.n ? MB_FILE : MB_NO;
}
static void md_files_top(int top) {
  top = top > md.files.n - MD_FILE_ROWS ? md.files.n - MD_FILE_ROWS : top;
  md.files.top = top < 0 ? 0 : top;
}

/* .f3mod files put in the mods folder by hand: brought in, then moved to mods/imported */
static void md_dropped_in(menu_state *m) {
  char dir[1200], from[1500], to[1500], file[200], base[120];
  DIR *d = s3_dir()[0] ? opendir(s3_dir()) : NULL;
  if (!d) return;
  char found[16][200];
  int n = 0;
  for (struct dirent *e; n < 16 && (e = readdir(d));)
    if (s3_is_mod(e->d_name) && e->d_name[0] != '.' && strlen(e->d_name) < sizeof found[0]) snprintf(found[n++], sizeof found[0], "%s", e->d_name);
  closedir(d);
  snprintf(dir, sizeof dir, "%s/imported", s3_dir());
  for (int i = 0; i < n; ++i) {
    snprintf(from, sizeof from, "%s/%s", s3_dir(), found[i]);
    md.msg_bad = 0;
    md_import_s3mod(m, from);
    if (md.msg_bad) continue; /* (one that is refused stays where it is) */
    s3_mkdirs(dir);
    snprintf(base, sizeof base, "%.*s", (int)(strlen(found[i]) - strlen(S3_EXT) > 110 ? 110 : strlen(found[i]) - strlen(S3_EXT)), found[i]);
    md_free_name(dir, base, s3_ends(found[i], S3_EXT) ? S3_EXT : S3_EXT_THEIRS, file, sizeof file);
    snprintf(to, sizeof to, "%s/%s", dir, file);
    rename(from, to);
  }
}

/* ---- text: a field, letters to press, or the keyboard. Android's own comes up when the field was opened by touch, or is touched; with a pad the letters here
 * are the easier ones ---- */

static const char MD_KEYS[2][51] = { "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_&!?'()+#,/:", "abcdefghijklmnopqrstuvwxyz0123456789.-_&!?'()+#,/:" };
static int md_phone; /* (there is such a keyboard: menu_mods_ask) */
static void md_ask_text(const char *title, char *to, size_t size) {
  snprintf(md.text.title, sizeof md.text.title, "%s", title);
  snprintf(md.text.buf, sizeof md.text.buf, "%s", to);
  md.text.to = to, md.text.size = size < sizeof md.text.buf ? size : sizeof md.text.buf;
#ifdef __SWITCH__ /* (its keyboard takes the pad too) */
  md.text.phone = md_phone;
#else
  md.text.phone = md_phone && !md.keys;
#endif
  md.text.at = (int)strlen(md.text.buf), md.text.back = md.focus, md.text.on = 1, md.focus = md.text.phone ? MB_TEXT_OK : MB_KEY;
}
static void md_text_type(const char *s) { /* (as many of them as there is room for) */
  char in[sizeof md.text.buf], *at = md.text.buf + md.text.at;
  const size_t left = md.text.size - strlen(md.text.buf), free_ = S3_TEXT(S3_LETTERS(md.text.size) - s3_letters(md.text.buf));
  snprintf(in, sizeof in, "%s", s), s3_clean(in, left < free_ ? left : free_);
  const size_t n = strlen(in);
  memmove(at + n, at, strlen(at) + 1), memcpy(at, in, n), md.text.at += (int)n;
  snd_menu(n ? SND_CURSOR : SND_CANCEL);
}
static int md_text_by(int d) { /* the place a letter before the cursor (-1) or after it (1) */
  const char *b = md.text.buf, *at = b + md.text.at, *to = b;
  unsigned c;
  if (d > 0) return (int)((*at ? s3_letter(at, &c) : at) - b);
  for (const char *p = b; p < at; p = s3_letter(p, &c)) to = p;
  return (int)(to - b);
}
static void md_text_go(int to) { snd_menu(to != md.text.at ? SND_CURSOR : SND_CANCEL), md.text.at = to; }
static void md_text_erase(int d) {
  const int to = md_text_by(d), a = to < md.text.at ? to : md.text.at, z = a == to ? md.text.at : to;
  snd_menu(a < z ? SND_CURSOR : SND_CANCEL);
  memmove(md.text.buf + a, md.text.buf + z, strlen(md.text.buf + z) + 1), md.text.at = a;
}
static void md_text_end(int keep) {
  if (keep) {
    char *b = md.text.buf;
    while (*b == ' ') ++b;
    size_t n = strlen(b);
    while (n && b[n - 1] == ' ') b[--n] = 0;
    snprintf(md.text.to, md.text.size, "%s", b);
    if (md.mode == MD_EDIT_PLATE) md.pl.dirty = 1;
    if (md.mode == MD_EDIT_LIVERY) md_lv_touched(0);
    if (md.mode == MD_EDIT_MUSIC && music_save(md.mu) != 0) md_say(1, MD_NOT_KEPT);
  }
  md.text.on = md.text.phone = 0, md.focus = md.text.back;
  snd_menu(keep ? SND_SELECT : SND_CANCEL);
}

/* ---- the buttons on the screen now ---- */

static md_btn *md_add(md_btn *b, int *n, int id, int look, int sign, float x, float y, float w, float h, const char *fmt, ...) {
  static md_btn none;
  md_btn *o = *n < MD_BTNS ? &b[(*n)++] : &none;
  memset(o, 0, sizeof *o);
  o->x = x, o->y = y, o->w = w, o->h = h, o->id = id, o->look = look, o->sign = sign;
  va_list a;
  va_start(a, fmt);
  vsnprintf(o->text, sizeof o->text, fmt, a);
  va_end(a);
  return o;
}
#define MD_BTN_H 62.0f
#define MD_TEXT 2.4f /* a button's letters */
/* one as wide as its words need, from x to the right, or (to_left) with its right end at x: where the next one goes */
static float md_put(md_btn *b, int *n, int id, int look, float x, float y, int to_left, const char *text) {
  const float w = hud_ui_text_width(text, MD_TEXT) + (md_wide() > 60.0f ? 38.0f : 28.0f);
  md_add(b, n, id, look, SIGN_NONE, to_left ? x - w : x, y, w, MD_BTN_H, "%s", text);
  return to_left ? x - w - 9.0f : x + w + 9.0f;
}
/* n of them across w, gap apart */
static md_btn *md_across(md_btn *b, int *n, int id, int look, int k, int of, float x, float w, float y, float h, const char *text) {
  const float gap = 5.0f, one = (w - gap * (float)(of - 1)) / (float)of;
  return md_add(b, n, id, look, SIGN_NONE, x + (one + gap) * (float)k, y, one, h, "%s", text);
}
#define MD_LOUD_W 172.0f /* a song's loudness: an arrow, the value, an arrow */
static const char *const MD_TAB_NAME[MD_TABS] = { "LIVERIES", "NAME PLATES", "MUSIC" };

/* a list's rows, as many as the screen shows, and the "new" one */
static void md_row_btns(md_btn *b, int *n, int list) {
  static const char *const NEW[MD_TABS] = { "NEW LIVERY", "NEW NAME PLATE", "NEW PACK" };
  const int songs = list == MD_SONGS, count = md_count(list), lines = md_lines(list);
  const float x = md_x0(), w = songs ? md_work_w() : md_list_w(), step = md_row_step(list);
  for (int i = md.top[list]; i < (songs ? count : lines) && i < md.top[list] + md_shown(list); ++i) {
    const float y = md_row_y(list) + step * (float)(i - md.top[list]), h = step - (songs ? 5.0f : 7.0f);
    char name[300];
    if (i < count) md_entry(list, i, name, sizeof name);
    else snprintf(name, sizeof name, "%s", NEW[list]);
    if (songs) {
      md_add(b, n, MB_SONG + i, BT_PLAIN, md.listen == i + 1 ? SIGN_STOP : SIGN_PLAY, x, y, 60.0f, h, "");
      if (i == md.row[list] && count > 1) {
        md_add(b, n, MB_UP, BT_PLAIN, SIGN_UP, x + w - 124.0f, y, 62.0f, h, "")->dim = !i;
        md_add(b, n, MB_DOWN, BT_PLAIN, SIGN_DOWN, x + w - 62.0f, y, 62.0f, h, "")->dim = i == count - 1;
      }
    }
    md_add(b, n, MB_ROW + i, songs ? BT_SONG : BT_ROW, SIGN_NONE, songs ? x + 60.0f : x, y, songs ? w - 60.0f : w, h, "%s", name)->on = i == md.row[list];
  }
}
/* the editors' row over the tools: small steps with the one chosen */
static void md_steps(md_btn *b, int *n, float y) {
  static const struct { int sign; const char *text; } T[4][4] = { { { SIGN_LEFT, "LEFT" }, { SIGN_RIGHT, "RIGHT" }, { SIGN_UP, "UP" }, { SIGN_DOWN, "DOWN" } }, { { SIGN_NONE, "SMALLER" }, { SIGN_NONE, "BIGGER" } },
                                                                  { { SIGN_LEFT, "TURN" }, { SIGN_RIGHT, "TURN" } }, { { SIGN_NONE, "FAINTER" }, { SIGN_NONE, "STRONGER" } } };
  const int of = md.tool == TOOL_MOVE ? 4 : 2;
  const float one = 142.0f, x = md_x0() + 0.5f * ((md.mode == MD_EDIT_LIVERY ? md_work_w() : md_x1() - md_x0()) - one * (float)of - 6.0f * (float)(of - 1));
  for (int i = 0; i < of; ++i) md_add(b, n, MB_STEP + i, BT_PLAIN, T[md.tool][i].sign, x + (one + 6.0f) * (float)i, y, one, 60.0f, "%s", T[md.tool][i].text);
}
static int md_fill_at(void) { /* the body's colour in the list, -1 one of the maker's own */
  for (int f = 0; f < MD_FILLS; ++f)
    if (MD_FILL[f].rgb == md.lv.l.fill) return f;
  return -1;
}
/* what the box that asks says yes to */
static const char *md_sure_word(void) { return md.sure == MB_DELETE ? "DELETE" : md.sure == MB_REMOVE ? "REMOVE" : "PUT BACK"; }

static int md_build(const menu_state *m, md_btn *b) {
  int n = 0;
  const float x0 = md_x0(), x1 = md_x1(), top = 44.0f; /* (top: the bar's buttons) */
  if (md.text.on && md.text.phone) {
    md_add(b, &n, MB_TEXT_NO, BT_PLAIN, SIGN_NONE, 586.0f, 224.0f, 120.0f, 62.0f, "CANCEL");
    md_add(b, &n, MB_TEXT_OK, BT_MAIN, SIGN_NONE, 712.0f, 224.0f, 139.0f, 62.0f, "OK");
    return n;
  }
  if (md.text.on) {
    for (int i = 0; i < 50; ++i) md_add(b, &n, MB_KEY + i, BT_PLAIN, SIGN_NONE, 172.0f + 68.4f * (float)(i % 10), 224.0f + 66.0f * (float)(i / 10), 63.0f, 60.0f, "%c", MD_KEYS[md.text.shift][i]);
    md_add(b, &n, MB_CASE, BT_PLAIN, SIGN_NONE, 172.0f, 560.0f, 84.0f, 62.0f, md.text.shift ? "ABC" : "abc");
    md_add(b, &n, MB_SPACE, BT_PLAIN, SIGN_NONE, 262.0f, 560.0f, 96.0f, 62.0f, "SPACE");
    md_add(b, &n, MB_BEFORE, BT_PLAIN, SIGN_LEFT, 364.0f, 560.0f, 54.0f, 62.0f, "");
    md_add(b, &n, MB_AFTER, BT_PLAIN, SIGN_RIGHT, 424.0f, 560.0f, 54.0f, 62.0f, "");
    md_add(b, &n, MB_ERASE, BT_PLAIN, SIGN_NONE, 484.0f, 560.0f, 96.0f, 62.0f, "ERASE");
    md_add(b, &n, MB_TEXT_NO, BT_PLAIN, SIGN_NONE, 586.0f, 560.0f, 120.0f, 62.0f, "CANCEL");
    md_add(b, &n, MB_TEXT_OK, BT_MAIN, SIGN_NONE, 712.0f, 560.0f, 139.0f, 62.0f, "OK");
    return n;
  }
  if (md.sure) {
    const float x = md_put(b, &n, MB_YES, md.sure == MB_RESET_ALL ? BT_MAIN : BT_RED, 250.0f, 424.0f, 0, md_sure_word());
    md_put(b, &n, MB_NO, BT_PLAIN, x, 424.0f, 0, md.sure == MB_RESET_ALL ? "CANCEL" : "KEEP IT");
    return n;
  }
  if (md.files.on) {
    for (int i = md.files.top; i < md.files.n && i < md.files.top + MD_FILE_ROWS; ++i) md_add(b, &n, MB_FILE + i, BT_FILE, SIGN_NONE, 172.0f, 176.0f + 65.0f * (float)(i - md.files.top), 664.0f, 60.0f, "%s", md.files.name[i])->on = md.keys && md.focus == MB_FILE + i;
    md_put(b, &n, MB_NO, md.want_for == MB_ADD ? BT_MAIN : BT_PLAIN, 851.0f, 578.0f, 1, md.want_for == MB_ADD ? "DONE" : "CANCEL");
    return n;
  }
  if (md.card) {
    md_add(b, &n, MB_NAME, BT_FIELD, SIGN_NONE, 200.0f, 258.0f, 624.0f, 66.0f, "NAME");
    md_add(b, &n, MB_MAKER, BT_FIELD, SIGN_NONE, 200.0f, 330.0f, 624.0f, 66.0f, "MADE BY");
    md_add(b, &n, MB_ABOUT, BT_FIELD, SIGN_NONE, 200.0f, 402.0f, 624.0f, 66.0f, "ABOUT IT");
    md_put(b, &n, MB_NO, BT_MAIN, 824.0f, 488.0f, 1, "DONE");
    return n;
  }
  if (md.mode != MD_LIST) { /* an editor: the bar's buttons */
    float x = md_put(b, &n, MB_DONE, BT_MAIN, x1, top, 1, "DONE");
    x = md_put(b, &n, MB_INFO, BT_PLAIN, x, top, 1, "NAME");
    if (md.mode == MD_EDIT_LIVERY) md_put(b, &n, MB_UNDO, BT_PLAIN, x, top, 1, "UNDO"), b[n - 1].dim = !md.lv.n_undo;
  }
  if (md.mode == MD_EDIT_PLATE) {
    static const char *const SHOWN[HUD_PARTS] = { "CLASS", "TITLE", "DRIVER", "SPEED", "KM/H", "POWER" };
    const hud_plate_layout *l = &md.pl.lay;
    const float w = x1 - x0;
    for (int i = 0; i < HUD_PARTS; ++i) md_across(b, &n, MB_PART + i, BT_TAB, i, HUD_PARTS, x0, w, MD_T, 60.0f, SHOWN[i])->on = i == md.pl.part;
    md_steps(b, &n, 528.0f);
    md_across(b, &n, MB_TOOL + TOOL_MOVE, BT_PLAIN, 0, 6, x0, w, 598.0f, 66.0f, "MOVE")->on = md.tool == TOOL_MOVE;
    md_across(b, &n, MB_TOOL + TOOL_SIZE, BT_PLAIN, 1, 6, x0, w, 598.0f, 66.0f, "SIZE")->on = md.tool == TOOL_SIZE;
    md_across(b, &n, MB_HIDE, BT_PLAIN, 2, 6, x0, w, 598.0f, 66.0f, l->part[md.pl.part].off ? "SHOW" : "HIDE");
    md_across(b, &n, MB_RESET, BT_PLAIN, 3, 6, x0, w, 598.0f, 66.0f, "PUT BACK");
    md_across(b, &n, MB_RESET_ALL, BT_PLAIN, 4, 6, x0, w, 598.0f, 66.0f, "PUT ALL BACK");
    md_across(b, &n, MB_PICTURE, BT_PLAIN, 5, 6, x0, w, 598.0f, 66.0f, "PICTURE");
    return n;
  }
  if (md.mode == MD_EDIT_LIVERY) {
    const liv_layer *l = md_layer();
    const float w = md_work_w(), px = x1 - md_side_w(), pw = md_side_w();
    static const char *const SIDE[LIV_SIDES + 1] = { "LEFT", "RIGHT", "TOP", "FRONT", "REAR", "UV", "LOOK ROUND" };
    const float big = md_wide() > 60.0f ? 156.0f : 118.0f, one = (w - big - 5.0f * LIV_SIDES) / LIV_SIDES;
    for (int i = 0; i <= LIV_SIDES; ++i) {
      md_btn *q = md_add(b, &n, MB_SIDE + i, BT_TAB, SIGN_NONE, x0 + (one + 5.0f) * (float)i, MD_T, i == LIV_SIDES ? big : one, 60.0f, "%s", SIDE[i]);
      if (i == LIV_FLAT && md.lv.zoom > 1.05f) snprintf(q->text, sizeof q->text, "UV X%.2g", (double)md.lv.zoom);
      q->on = i == md.lv.side;
    }
    if (l && !MDL_BIG) md_steps(b, &n, 528.0f);
    static const struct { int id; const char *text; } T[8] = { { MB_TOOL + TOOL_MOVE, "MOVE" }, { MB_TOOL + TOOL_SIZE, "SIZE" }, { MB_TOOL + TOOL_TURN, "TURN" }, { MB_TOOL + TOOL_SEEN, "FADE" },
                                                                     { MB_FLIP, "FLIP" }, { MB_OTHER, "OTHER SIDE" }, { MB_COPY, "COPY" }, { MB_REMOVE, "REMOVE" } };
    const float gap = 9.0f; /* (what acts at once stands apart from the four tools, and Remove from all) */
    for (int i = 0; i < 8; ++i) {
      md_btn *q = md_across(b, &n, T[i].id, i == 7 ? BT_RED : BT_PLAIN, i, 8, x0, w - 2.0f * gap, 598.0f, 66.0f, T[i].text);
      q->x += i > 6 ? 2.0f * gap : i > 3 ? gap : 0;
      q->on = l && i < 4 && md.tool == i, q->dim = !l || (l->side == LIV_FLAT && i != 3 && i != 7); /* (a painted sheet lies as it is) */
    }
    if (md.lv.colors) { /* the body's colours, in the pictures' place */
      for (int i = 0; i < MD_FILLS; ++i)
        md_add(b, &n, MB_COLOR + i, BT_COLOR, SIGN_NONE, px + (0.5f * pw + 3.0f) * (float)(i % 2), 164.0f + 61.5f * (float)(i / 2), 0.5f * pw - 3.0f, 57.0f, "%s", MD_FILL[i].name)->on = i == md_fill_at();
    } else {
      float y = 166.0f;
      for (int i = md.lv.ltop; i < md.lv.l.n && i < md.lv.ltop + MDL_ROWS; ++i, y += 70.0f) { /* (the topmost first) */
        const int k = md.lv.l.n - 1 - i, on = k == md.lv.layer;
        char name[24];
        snprintf(name, sizeof name, "%s", md.lv.l.layer[k].pic);
        md_file_name(name);
        if (on && md.lv.l.n > 1) {
          md_add(b, &n, MB_UP, BT_PLAIN, SIGN_UP, x1 - 88.0f, y, 44.0f, 64.0f, "")->dim = k == md.lv.l.n - 1;
          md_add(b, &n, MB_DOWN, BT_PLAIN, SIGN_DOWN, x1 - 44.0f, y, 44.0f, 64.0f, "")->dim = !k;
        }
        md_add(b, &n, MB_LAYER + k, BT_LAYER, SIGN_NONE, px, y, pw, 64.0f, "%s", name)->on = on;
      }
      md_add(b, &n, MB_PICTURE, BT_MAIN, SIGN_NONE, px, y, pw, 60.0f, "+ ADD A PICTURE");
    }
    const int f = md_fill_at();
    md_add(b, &n, MB_FILL, BT_PLAIN, SIGN_NONE, x1 - 0.55f * pw, 602.0f, 0.55f * pw, MD_BTN_H, "%s", md.lv.colors ? "BACK" : f < 0 ? "CUSTOM" : f == 0 ? "OWN" : MD_FILL[f].name);
    return n;
  }
  if (md.mode == MD_EDIT_MUSIC) {
    const int none = !md_count(MD_SONGS), k = md.row[MD_SONGS];
    md_row_btns(b, &n, MD_SONGS);
    float x = md_put(b, &n, MB_ADD, BT_MAIN, x0, 602.0f, 0, "ADD SONGS");
    if (!none) {
      x = md_put(b, &n, MB_LISTEN, BT_PLAIN, x, 602.0f, 0, md.listen == k + 1 ? "STOP" : "LISTEN");
      md_put(b, &n, MB_TITLE, BT_PLAIN, x, 602.0f, 0, "TITLE");
      x = md_put(b, &n, MB_REMOVE, BT_RED, x0 + md_work_w(), 602.0f, 1, "REMOVE");
      const int loud = music_at(md.mu)->song[k].loud; /* (its value is between the two: md_draw_button) */
      md_add(b, &n, MB_QUIETER, BT_PLAIN, SIGN_LEFT, x - MD_LOUD_W, 602.0f, 44.0f, MD_BTN_H, "")->dim = loud <= -MUSIC_LOUD;
      md_add(b, &n, MB_LOUDER, BT_PLAIN, SIGN_RIGHT, x - 44.0f, 602.0f, 44.0f, MD_BTN_H, "")->dim = loud >= MUSIC_LOUD;
    }
    md_add(b, &n, MB_COVER, BT_PLAIN, SIGN_NONE, x1 - md_side_w(), MD_T + md_side_w() + 8.0f, md_side_w(), MD_BTN_H, "CHOOSE THE COVER");
    return n;
  }
  /* the tabs */
  float x = x0 + hud_ui_label_width("Mods", 36.0f) + (md_wide() > 60.0f ? 44.0f : 22.0f);
  for (int i = 0; i < MD_TABS; ++i) {
    char t[32];
    snprintf(t, sizeof t, "%s %d", MD_TAB_NAME[i], md_count(i));
    const float w = hud_ui_text_width(t, MD_TEXT) + (md_wide() > 60.0f ? 44.0f : 26.0f);
    md_add(b, &n, MB_TAB + i, BT_TAB, SIGN_NONE, x, top, w, MD_BTN_H, "%s", t)->on = i == md.tab, x += w + 6.0f;
  }
  md_put(b, &n, MB_IMPORT, BT_MAIN, x1, top, 1, "IMPORT");
  const int tab = md.tab, row = md.row[tab], in_use = !md_new_row() && md_in_use(m, tab, row);
  if (tab == MD_LIVERIES) md_put(b, &n, MB_CAR, BT_PLAIN, x0 + md_list_w(), MD_T, 1, "CHANGE CAR");
  md_row_btns(b, &n, tab);
  const float rx = md_right(), y = 602.0f, half = 0.5f * (x1 - rx) + 10.0f;
  if (md_new_row()) { /* the ways to start one: two columns of words over these (draw_md_new) */
    if (tab == MD_LIVERIES && md.lv.n >= LIV_SLOTS) return n;
    md_put(b, &n, MB_NEW, BT_MAIN, rx, y - (tab == MD_MUSIC ? 0.0f : 71.0f), 0, tab == MD_LIVERIES ? "OPEN THE EDITOR" : tab == MD_PLATES ? "MAKE A PLAIN ONE" : "MAKE A PACK");
    if (tab == MD_MUSIC) return n;
    md_put(b, &n, MB_TEMPLATE, BT_PLAIN, rx + half, y - 71.0f, 0, "1. SAVE THE TEMPLATE");
    md_put(b, &n, MB_OWN, BT_PLAIN, rx + half, y, 0, "2. ADD MY PICTURE");
    return n;
  }
  if (tab == MD_MUSIC) { /* its first songs, to listen to */
    const music_pack *mp = music_at(row);
    for (int i = 0; i < mp->n && i < 5; ++i) {
      const int more = i == 4 && mp->n > 5;
      md_add(b, &n, more ? MB_SONG + MUSIC_SONGS : MB_SONG + i, BT_PLAIN, more ? SIGN_NONE : md.listen == i + 1 ? SIGN_STOP : SIGN_PLAY, rx, 306.0f + 57.0f * (float)i, more ? x1 - rx : 60.0f, 53.0f, "%s", "");
      if (more) snprintf(b[n - 1].text, sizeof b[n - 1].text, "AND %d MORE SONGS", mp->n - 4);
    }
  }
  const int arcade = tab == MD_PLATES && !row, own = !arcade && !(tab == MD_LIVERIES && md.lv.locked[row]); /* (a locked livery is as its maker made it) */
  x = md_put(b, &n, MB_USE, in_use && !arcade ? BT_PLAIN : BT_MAIN, rx, y, 0,
             in_use ? (arcade ? "IN USE" : "TAKE IT OFF") : tab == MD_PLATES ? "USE IT" : tab == MD_MUSIC ? "USE ON ALL MY CARS" : "USE ON MY CAR");
  if (own) x = md_put(b, &n, MB_EDIT, BT_PLAIN, x, y, 0, "EDIT"), md_put(b, &n, MB_EXPORT, BT_PLAIN, x, y, 0, "EXPORT");
  if (!arcade) md_put(b, &n, MB_DELETE, BT_RED, x1, y, 1, "DELETE");
  return n;
}

/* ---- what a button does ---- */

/* an editor's way out: back on the list, on what was edited */
static void md_close(menu_state *m) {
  if (md.mode == MD_EDIT_PLATE) md_plate_close();
  else if (md.mode == MD_EDIT_LIVERY) md_lv_close(m);
  else md.mode = MD_LIST, md.focus = MB_EDIT, md.listen = 0, md_forget();
}

static void md_leave(menu_state *m) {
  md_forget(), md_thumbs_forget();
  extras_back(m);
}
/* the livery editor's own buttons: 1 one of them */
static int md_lv_do(int id) {
  liv_layer *l = md_layer(), *a = md.lv.l.layer;
  const int i = md.lv.layer, n = md.lv.l.n;
  if (id >= MB_SIDE && id <= MB_SIDE + LIV_SIDES) md_lv_side(id - MB_SIDE);
  else if (id >= MB_LAYER && id < MB_LAYER + LIV_LAYERS) md_lv_select(id - MB_LAYER);
  else if (id == MB_UNDO) {
    if (!md.lv.n_undo) return 1;
    md.lv.l = md.lv.undo[--md.lv.n_undo];
    md_lv_touched(0), md_lv_select(i < md.lv.l.n ? i : md.lv.l.n - 1);
  } else if (id == MB_FILL) {
    md.lv.colors ^= 1;
  } else if (id >= MB_COLOR && id < MB_COLOR + MD_FILLS) {
    md_lv_touched(1), md.lv.l.fill = MD_FILL[id - MB_COLOR].rgb;
  } else if (id != MB_FLIP && id != MB_COPY && id != MB_OTHER && id != MB_REMOVE && id != MB_UP && id != MB_DOWN) {
    return 0;
  } else if (!l || ((id == MB_COPY || id == MB_OTHER) && n >= LIV_LAYERS) || (l->side == LIV_FLAT && (id == MB_OTHER || id == MB_COPY || id == MB_FLIP)) || (id == MB_UP && i == n - 1) || (id == MB_DOWN && !i)) {
    snd_menu(SND_CANCEL);
    if ((id == MB_COPY || id == MB_OTHER) && n >= LIV_LAYERS) md_say(1, "A livery has %d pictures at most", LIV_LAYERS);
    return 1;
  } else {
    md_lv_touched(1);
    if (id == MB_FLIP) l->flip ^= 1;
    if (id == MB_UP || id == MB_DOWN) {
      const int to = id == MB_UP ? i + 1 : i - 1;
      const liv_layer t = a[i];
      a[i] = a[to], a[to] = t, md_lv_select(to);
    }
    if (id == MB_COPY || id == MB_OTHER) {
      liv_layer q = *l;
      if (id == MB_COPY) q.x += 0.1f * q.w, q.y -= 0.1f * q.w;
      else { /* (the same place of the car's other half; not mirrored, so that words can be read) */
        static const signed char TO[5] = { LIV_RIGHT, LIV_LEFT, LIV_TOP, LIV_REAR, LIV_FRONT };
        q.side = TO[q.side], q.turn = -q.turn;
        if (q.side == LIV_TOP) q.y = -q.y;
        else q.x = -q.x;
      }
      memmove(a + i + 2, a + i + 1, sizeof *a * (size_t)(n - i - 1));
      a[i + 1] = q, ++md.lv.l.n;
      md_lv_select(i + 1), md_lv_put(q.x, q.y, q.w, q.turn);
    }
    if (id == MB_REMOVE) {
      memmove(a + i, a + i + 1, sizeof *a * (size_t)(n - i - 1));
      memset(&a[--md.lv.l.n], 0, sizeof *a);
      md_lv_select(i < md.lv.l.n ? i : md.lv.l.n - 1);
      if (!md.lv.l.n) md.focus = MB_PICTURE;
    }
  }
  snd_menu(SND_CURSOR);
  return 1;
}
/* the chosen tool on the chosen picture or part: x to the right, y down (steps of their own size); size and see through take right and up as more */
static void md_tool(float x, float y) {
  const float more = x - y;
  if (md.mode == MD_EDIT_PLATE) {
    const int p = md.pl.part;
    const hud_plate_layout *o = &md.pl.lay;
    if (md.tool == TOOL_MOVE) md_part_put(p, o->part[p].x + 0.35f * x, o->part[p].y + 0.35f * y, o->part[p].size);
    else md_part_size(p, o->part[p].size + 0.01f * more);
    return;
  }
  liv_layer *l = md_layer();
  float mid[2];
  if (!l) return;
  if (md.lv.rest > 20 || !md.lv.dirty) md_lv_touched(1); /* (what goes on without a pause is one change) */
  md_lv_touched(0);
  if (md.tool == TOOL_MOVE) {
    const float k = 1.5f * md_lv_map(mid);
    md_lv_move(k * x, -k * y), md_lv_show();
  } else if (md.tool == TOOL_SIZE) md_lv_put(l->x, l->y, l->w * (1.0f + 0.01f * more), l->turn);
  else if (md.tool == TOOL_TURN) md_lv_put(l->x, l->y, l->w, l->turn - more);
  else l->alpha += 0.01f * more, l->alpha = l->alpha < 0.1f ? 0.1f : l->alpha > 1.0f ? 1.0f : l->alpha;
}
static void md_step_btn(int i) {
  static const signed char TO[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
  md_tool(2.0f * TO[i][0], 2.0f * TO[i][1]);
}
static void md_do(menu_state *m, int id) {
  music_pack *mp = md.mode == MD_EDIT_MUSIC ? music_at(md.mu) : NULL;
  s3_info *info = mp ? &mp->info : md.mode == MD_EDIT_LIVERY ? &md.lv.l.info : &md.info;
  const int row = md.row[md_list()], sure = md.sure; /* (what the box asked about, when this is its YES) */
  if (id >= MB_STEP && id < MB_STEP + 4) {
    md_step_btn(id - MB_STEP), snd_menu(SND_CURSOR);
    return;
  }
  if (!s3_dir()[0] && id >= MB_NEW && id <= MB_DELETE) {
    md_say(1, "Mods are off (MT3DX_NO_MODS)");
    return;
  }
  md.grab = 0;
  if (id >= MB_TOOL && id < MB_TOOL + 4) { /* (with the pad or the keys: the arrows work it at once) */
    md.tool = id - MB_TOOL, md.grab = md.keys, snd_menu(SND_CURSOR);
    return;
  }
  if (md.files.on) { /* (songs: one after the other, until DONE) */
    char path[1500];
    const int songs = md.want_for == MB_ADD, i = id - MB_FILE;
    if (i >= 0 && i < md.files.n) snprintf(path, sizeof path, "%s/%s", md_files_dir(), md.files.name[i]);
    if (id == MB_NO || !songs) md.files.on = 0, md.focus = md.want_for;
    if (id == MB_NO) snd_menu(songs ? SND_SELECT : SND_CANCEL);
    else if (i >= 0 && i < md.files.n) md_file(m, path);
    return;
  }
  if (id == MB_YES) id = sure;
  else if (id == MB_DELETE || id == MB_RESET_ALL || (id == MB_REMOVE && mp)) {
    md.sure = id, md.focus = MB_NO, snd_menu(SND_SELECT);
    return;
  }
  if (sure) md.sure = 0, md.focus = sure;
  if (id == MB_SONG + MUSIC_SONGS) id = MB_EDIT;
  if (id >= MB_SONG && id < MB_SONG + MUSIC_SONGS) {
    if (mp) md_select(MD_SONGS, id - MB_SONG);
    else md.mu = row;
    md.listen = md.listen == id - MB_SONG + 1 ? 0 : id - MB_SONG + 1;
    return;
  }
  if (id >= MB_KEY && id < MB_KEY + 50) {
    md_text_type((const char[2]){ MD_KEYS[md.text.shift][id - MB_KEY], 0 });
    return;
  }
  if (id >= MB_TAB && id < MB_TAB + MD_TABS) {
    const int up = md.focus >= MB_TAB && md.focus < MB_KEY; /* (from the tabs with the pad: it stays there) */
    md.tab = id - MB_TAB, md.listen = 0, md_select(md.tab, md.row[md.tab]);
    md.focus = up ? id : MB_ROW + md.row[md.tab];
    snd_menu(SND_CURSOR);
    return;
  }
  if (id >= MB_PART && id < MB_PART + HUD_PARTS) {
    md.pl.part = id - MB_PART, md.grab = 0;
    snd_menu(SND_CURSOR);
    return;
  }
  if (id >= MB_ROW && id < MB_ROW + 1000) {
    if (mp && id - MB_ROW == row) id = MB_LISTEN;
    else if (id - MB_ROW == row) md.focus = md_new_row() ? MB_NEW : MB_USE, snd_menu(SND_SELECT); /* (a second press: on to what can be done with it) */
    else md_select(md_list(), id - MB_ROW), snd_menu(SND_CURSOR);
    if (id != MB_LISTEN) return;
  }
  if (md.mode == MD_EDIT_LIVERY && md_lv_do(id)) return;
  const int p = md.pl.part;
  switch (id) {
  case MB_NO: snd_menu(sure ? SND_CANCEL : SND_SELECT), md.focus = md.card ? MB_INFO : md.focus, md.card = 0; return;
  case MB_INFO: md.card = 1, md.focus = MB_NAME, snd_menu(SND_SELECT); return;
  case MB_CAR: snd_menu(SND_SELECT), viewer_pick(m, 3); return;
  case MB_SPACE: md_text_type(" "); return;
  case MB_CASE: md.text.shift ^= 1, snd_menu(SND_CURSOR); return;
  case MB_ERASE: md_text_erase(-1); return;
  case MB_BEFORE: case MB_AFTER: md_text_go(md_text_by(id == MB_AFTER ? 1 : -1)); return;
  case MB_TEXT_OK: md_text_end(1); return;
  case MB_TEXT_NO: md_text_end(0); return;
  case MB_NEW:
    if (md.tab == MD_LIVERIES) md_lv_new(m);
    if (md.tab == MD_PLATES) md_plate_new();
    if (md.tab == MD_MUSIC) {
      const int i = music_new("My music");
      if (i < 0) md_say(1, MD_NO_WRITE);
      else md_select(MD_MUSIC, i), md_forget(), md_music_edit(i), snd_menu(SND_SELECT);
    }
    return;
  case MB_IMPORT: snd_menu(SND_SELECT), md_ask_file(id, "*.f3mod *.s3mod"); return;
  case MB_OWN: snd_menu(SND_SELECT), md_ask_file(id, "*.png *.jpg *.jpeg"); return;
  case MB_TEMPLATE:
    if (md.tab == MD_LIVERIES) md_lv_template(m);
    else if (hud_plate_template() == 0) md_say(0, "Saved: mods/nameplate/template.png"), snd_menu(SND_START);
    else md_say(1, MD_NO_WRITE);
    return;
  case MB_ADD: snd_menu(SND_SELECT), md_ask_file(id, MUSIC_KINDS); return;
  case MB_LISTEN: md.listen = md.listen == row + 1 ? 0 : row + 1; return;
  case MB_QUIETER: case MB_LOUDER: /* (heard at once) */
    if (abs(mp->song[row].loud + (id == MB_LOUDER ? 1 : -1)) > MUSIC_LOUD) return;
    mp->song[row].loud += id == MB_LOUDER ? 1 : -1, md.listen = row + 1;
    if (music_save(md.mu) != 0) md_say(1, MD_NOT_KEPT);
    return;
  case MB_TITLE: snd_menu(SND_SELECT), md_ask_text("THE SONG'S TITLE", mp->song[row].title, sizeof mp->song[row].title); return;
  case MB_REMOVE:
    md.listen = 0, music_remove(md.mu, row), md_select(MD_SONGS, row);
    if (!mp->n) md.focus = MB_ADD;
    snd_menu(SND_CANCEL);
    return;
  case MB_UP: case MB_DOWN: {
    const int to = row + (id == MB_UP ? -1 : 1);
    if (to < 0 || to >= mp->n) {
      snd_menu(SND_CANCEL);
      return;
    }
    const music_song s = mp->song[row];
    char *path = mp->path[row];
    mp->song[row] = mp->song[to], mp->song[to] = s;
    mp->path[row] = mp->path[to], mp->path[to] = path;
    md.listen = md.listen == row + 1 ? to + 1 : md.listen == to + 1 ? row + 1 : md.listen;
    md_select(MD_SONGS, to), snd_menu(SND_CURSOR);
    if (music_save(md.mu) != 0) md_say(1, MD_NOT_KEPT);
    return;
  }
  case MB_USE:
    if (md.tab == MD_LIVERIES) {
      md_lv_use(m, md.lv.slot[row]);
      return;
    }
    if (md.tab == MD_MUSIC) {
      md_music_use(m, row);
      return;
    }
    if (md.tab == MD_PLATES && hud_plate_use(hud_plate_now() == row - 1 ? -1 : row - 1) != 0) md_say(1, "Its picture cannot be used"); /* (in use already: the arcade's again) */
    else snd_menu(SND_START);
    return;
  case MB_EDIT:
    snd_menu(SND_SELECT);
    if (md.tab == MD_LIVERIES) md_lv_edit(m, md.lv.slot[row]);
    if (md.tab == MD_PLATES) md_plate_edit(row - 1);
    if (md.tab == MD_MUSIC) md_music_edit(row);
    return;
  case MB_EXPORT:
    if (md.tab == MD_LIVERIES) md_lv_export(m);
    else if (md.tab == MD_PLATES) md_plate_export(row - 1);
    else if (md.tab == MD_MUSIC) {
      const int i = row;
      char to[1300], why[96];
      md_export_path(music_at(i)->info.name[0] ? music_at(i)->info.name : music_at(i)->id, to, sizeof to);
      if (music_export(i, to, why, sizeof why) == 0) md_exported(to);
      else md_say(1, "%s", why);
    }
    return;
  case MB_DELETE:
    if (md.tab == MD_LIVERIES) {
      const cardb_color *c = md_car(m);
      const int slot = md.lv.slot[row];
      for (int k = 0; k < m->n_own; ++k) { /* (no car goes on wearing what is not there: the next one in that slot would be put on it) */
        unsigned char *w = &m->livery[m->own[k].maker][md_slot(&m->own[k])];
        if (*w == slot && color_of(m->own[k].maker, m->own[k].car, m->own[k].color, 0)->pack == c->pack) *w = 0, m->garage_changed = 1;
      }
      s3_remove(liv_dir(md_car_id(m), slot)), liv_changed(), md.shown = 0, md_lv_scan(m);
    }
    if (md.tab == MD_PLATES) md_plate_delete(row - 1);
    if (md.tab == MD_MUSIC) music_delete(row);
    md_forget(), md_select(md.tab, row);
    md.focus = MB_ROW + md.row[md.tab];
    snd_menu(SND_CANCEL);
    return;
  case MB_HIDE: md.pl.lay.part[p].off ^= 1, md.pl.dirty = 1, snd_menu(SND_CURSOR); return;
  case MB_RESET: md_part_put(p, 0, 0, 1), md.pl.lay.part[p].off = 0, snd_menu(SND_CURSOR); return;
  case MB_RESET_ALL:
    hud_plate_default(&md.pl.lay), md.pl.dirty = 1;
    snd_menu(SND_CURSOR);
    return;
  case MB_COVER:
  case MB_PICTURE: snd_menu(SND_SELECT), md_ask_file(id, "*.png *.jpg *.jpeg"); return;
  case MB_NAME: snd_menu(SND_SELECT), md_ask_text("NAME", info->name, sizeof info->name); return;
  case MB_MAKER: snd_menu(SND_SELECT), md_ask_text("MADE BY", info->maker, sizeof info->maker); return;
  case MB_ABOUT: snd_menu(SND_SELECT), md_ask_text("ABOUT IT", info->note, sizeof info->note); return;
  case MB_DONE: md_close(m), snd_menu(SND_SELECT); return;
  }
  (void)m;
}

/* ---- the step ---- */

/* the button nearest the one in focus, that way */
static int md_next(const md_btn *b, int n, int dx, int dy) {
  int at = -1, best = -1;
  float least = 1e9f;
  for (int i = 0; i < n; ++i)
    if (b[i].id == md.focus) at = i;
  if (at < 0) return md_rows() ? MB_ROW : n ? b[0].id : 0;
  const float x = b[at].x + 0.5f * b[at].w, y = b[at].y + 0.5f * b[at].h;
  for (int i = 0; i < n; ++i) {
    const float ex = b[i].x + 0.5f * b[i].w - x, ey = b[i].y + 0.5f * b[i].h - y, to = dx ? ex * (float)dx : ey * (float)dy;
    float off = dx ? fabsf(ey) : fabsf(ex) - 0.5f * b[at].w; /* (a wide button is over all of those under it) */
    if (i == at || to < 4.0f) continue;
    if (dx && off > 0.5f * b[at].h) continue; /* (sideways: its own row) */
    off = off < 0 ? 0 : off;
    if (to + 2.0f * off < least) least = to + 2.0f * off, best = i;
  }
  return best < 0 ? md.focus : b[best].id;
}

static void md_enter(menu_state *m) {
  go(m, MENU_MODS);
  md.mode = MD_LIST, md.text.on = md.grab = md.sure = md.card = md.files.on = md.drag = md.listen = 0, md.msg_t = 0, md.want = NULL;
  md_forget(), md_thumbs_forget();
  if (!s3_dir()[0]) md_say(1, "Mods are off (MT3DX_NO_MODS)");
  hud_plates_scan(), music_scan(), md_car_keep(m);
  md_dropped_in(m);
  md_select(md.tab, md.tab == MD_PLATES && md.row[MD_PLATES] == 0 ? hud_plate_now() + 1 : md.row[md.tab]);
  if (md.focus != MB_USE) md.focus = MB_ROW + md.row[md.tab];
}

static void mods_step(menu_state *m, const menu_in *in) {
  md_btn b[MD_BTNS];
  ++md.tick;
  if (md.msg_t) --md.msg_t;
  if (in->dx || in->dy || (in->ok && !m->tap)) md.keys = 1;
  if (md.mode == MD_EDIT_LIVERY && !md.text.on) {
    if (md.lv.bake) md.lv.bake = liv_edit_bake(&md.lv.l) > 0 ? 2 : 0; /* (2: its pictures are still being read) */
    if (md.lv.dirty && ++md.lv.rest == 60) md_lv_keep(); /* (written when the hand is off it) */
  }
  if (md.mode == MD_LIST) md_look(m);
  if (md.drag == DRAG_PRESS && !md.moved && md.hold_id && ++md.hold > 24 && md.hold % 4 == 0) md_step_btn(md.hold_id - MB_STEP); /* (a step's button held) */
  if (md.grab) { /* the tool worked with the pad or the keys: a step a press, on while held */
    const int held = m->vw.held;
    float ax = m->axis_raw[AXIS_LEFTX], ay = m->axis_raw[AXIS_LEFTY], rx = m->axis_raw[AXIS_RIGHTX], ry = m->axis_raw[AXIS_RIGHTY];
    ax = fabsf(ax) < 0.25f ? 0 : ax, ay = fabsf(ay) < 0.25f ? 0 : ay, rx = fabsf(rx) < 0.25f ? 0 : rx, ry = fabsf(ry) < 0.25f ? 0 : ry;
    ax += (float)(((held & 2) != 0) - ((held & 1) != 0)), ay += (float)(((held & 8) != 0) - ((held & 4) != 0)), ry += (float)(((held & 32) != 0) - ((held & 16) != 0));
    if (ax || ay || in->dx || in->dy) md_tool(ax + (float)in->dx, ay + (float)in->dy);
    const liv_layer *l = md.mode == MD_EDIT_LIVERY ? md_layer() : NULL;
    if (l && (rx || ry)) md_lv_touched(0), md_lv_put(l->x, l->y, l->w * (1.0f - 0.012f * ry), l->turn - 1.2f * rx); /* (the right stick: its size and turn, whatever the tool) */
    if ((md.mode == MD_EDIT_LIVERY && !l) || in->ok || in->back) md.grab = 0, snd_menu(SND_SELECT);
    if (!m->tap) return;
  }
  if (md.wheel != 0.0f && md.files.on) md_files_top(md.files.top - (md.wheel > 0 ? 1 : -1)), md.wheel = 0.0f;
  if (md.wheel != 0.0f) {
    const int p = md.pl.part, w = md.wheel > 0 ? 1 : -1;
    if (md.mode == MD_EDIT_PLATE && !md.text.on && !md.sure && !md.card && !md.files.on) md_part_size(p, md.pl.lay.part[p].size + 0.05f * (float)w);
    const liv_layer *l = md_layer();
    if (md.mode == MD_EDIT_LIVERY && md.lv.side == LIV_FLAT && !md.text.on && !md.card) md_lv_zoom(w > 0 ? 1.25f : 0.8f, md.wx, md.wy);
    else if (md.mode == MD_EDIT_LIVERY && l && !md.text.on && !md.card) {
      if (md.lv.rest > 20 || !md.lv.dirty) md_lv_touched(1); /* (a turn of the wheel is one change) */
      md_lv_touched(0), md_lv_put(l->x, l->y, l->w * (w > 0 ? 1.05f : 1 / 1.05f), l->turn);
    }
    if (md_rows() && md_lines(md_list())) md_select(md_list(), md.row[md_list()] - w), md.focus = MB_ROW + md.row[md_list()];
    md.wheel = 0.0f;
  }
  const int list = md_list();
  if (in->back) {
    if (md.text.on) md_text_end(0);
    else if (md.sure || md.card || md.files.on) md_do(m, MB_NO);
    else if (md.lv.colors && md.mode == MD_EDIT_LIVERY) md.lv.colors = 0, md.focus = MB_FILL, snd_menu(SND_CANCEL);
    else if (md.mode != MD_LIST) md_close(m), snd_menu(SND_CANCEL);
    else if (md.keys && (md.focus < MB_ROW || md.focus >= MB_KEY)) md.focus = MB_ROW + md.row[md.tab], snd_menu(SND_CANCEL);
    else snd_menu(SND_CANCEL), md_leave(m);
    return;
  }
  if (md.files.on && in->dy && md.focus >= MB_FILE) { /* on the files: more of them than are shown */
    const int to = md.focus - MB_FILE + in->dy;
    if (to >= 0 && to < md.files.n) {
      if (to < md.files.top) md_files_top(to);
      if (to >= md.files.top + MD_FILE_ROWS) md_files_top(to - MD_FILE_ROWS + 1);
      md.focus = MB_FILE + to, snd_menu(SND_CURSOR);
      return;
    }
    if (to < 0) return;
  }
  int n = md_build(m, b);
  if (in->dy && md_rows() && md.focus >= MB_ROW && md.focus < MB_TAB) { /* on the list: its rows, more of them than are shown */
    const int to = md.row[list] + in->dy;
    if (to >= 0 && to < (list == MD_SONGS ? md_count(list) : md_lines(list))) {
      md_select(list, to), md.focus = MB_ROW + md.row[list], snd_menu(SND_CURSOR);
      return;
    }
    if (to >= 0 && md.mode == MD_LIST) return;
  }
  if (in->dy && md.mode == MD_EDIT_LIVERY && md.focus >= MB_LAYER && md.focus < MB_COLOR && !md.card && !md.text.on && !md.files.on) { /* (the pictures too: the topmost first) */
    const int to = md.lv.layer - in->dy;
    if (to >= 0 && to < md.lv.l.n) {
      md_lv_select(to), md.focus = MB_LAYER + to, snd_menu(SND_CURSOR);
      return;
    }
  }
  if (in->dx || in->dy) {
    const int tabs = md.focus >= MB_TAB && md.focus < MB_KEY;
    int to = md_next(b, n, in->dx, in->dx ? 0 : in->dy);
    if (md.focus >= MB_ROW && md.focus < MB_TAB && in->dx > 0 && md.mode == MD_LIST) to = md_new_row() ? MB_NEW : MB_USE; /* (from the list to what can be done) */
    if (tabs && in->dy > 0) to = MB_ROW;
    if (md_rows() && to >= MB_ROW && to < MB_TAB) to = MB_ROW + md.row[list]; /* (back on the list: its chosen row) */
    if (to >= MB_TAB && to < MB_KEY) {
      if (tabs && to != md.focus) {
        md_do(m, to);
        return;
      }
      to = MB_TAB + md.tab;
    }
    if (to >= MB_LAYER && to < MB_COLOR && md.focus < MB_LAYER) to = md.lv.layer >= 0 ? MB_LAYER + md.lv.layer : to;
    if (md.files.on && to >= MB_FILE && md.focus < MB_FILE) to = MB_FILE + md.files.top + (md.files.n - md.files.top < MD_FILE_ROWS ? md.files.n - md.files.top : MD_FILE_ROWS) - 1; /* (up from the button: the last one shown) */
    if (to != md.focus) md.focus = to, snd_menu(SND_CURSOR);
  }
  if (in->ok)
    for (int i = 0; i < n; ++i)
      if (b[i].id == md.focus) {
        if (b[i].dim) snd_menu(SND_CANCEL);
        else md_do(m, md.focus);
        return;
      }
}

/* the pointer: a press on a button does it when let go there; one on nothing drags what the editor shows. The back key is menu_touch's */
static int md_hit(menu_state *m, float x, float y) {
  md_btn b[MD_BTNS];
  const int n = md_build(m, b);
  for (int i = 0; i < n; ++i)
    if (x >= b[i].x - 2 && x < b[i].x + b[i].w + 2 && y >= b[i].y - 2 && y < b[i].y + b[i].h + 2) return b[i].dim ? -1 : b[i].id;
  return 0;
}
/* the way back is on the bottom bar here (the top one has the editors' buttons where the other screens' back key is): a key of its own with the touch HUD, the
   arcade's "Cancel" for the mouse */
static const float MD_BACK[4] = { 14.0f, 678.0f, 118.0f, 62.0f }, MD_CANCEL[4] = { 312.0f, 676.0f, 158.0f, 66.0f }; /* (the first from the bar's left end) */
static int mods_back_at(float x, float y) {
  const int touch = hud_style() == HUD_STYLE_TOUCH;
  const float *q = touch ? MD_BACK : MD_CANCEL, left = q[0] + (touch ? md_x0() : 0.0f);
  return (touch || !md.msg_t) && x >= left && x < left + q[2] && y >= q[1] && y < q[1] + q[3] ? HUD_MENU_BACK : 0;
}
static void mods_pointer(menu_state *m, void *id, int phase, float x, float y) {
  const int box = md.text.on || md.sure || md.card || md.files.on; /* (one of those is over the editor) */
  if (phase == TOUCH_BEGAN) {
    if (md.drag != DRAG_PRESS && md.drag != DRAG_LOOK && md.drag && md.mode == MD_EDIT_LIVERY && !md.lv.finger2 && id != md.finger) md.lv.finger2 = id, md.lv.qx = x, md.lv.qy = y;
    if (md.drag) return;
    md.lv.finger2 = NULL;
    md.drag = DRAG_PRESS, md.finger = id, md.moved = 0, md.px = md.sx = x, md.py = md.sy = y;
    const int hit = md_hit(m, x, y);
    md.keys = 0, md.hold = 0, md.hold_id = hit >= MB_STEP && hit < MB_STEP + 4 ? hit : 0;
    md.scroll = md.files.on ? 3 : box ? 0 : md_rows() && x < (md.mode == MD_LIST ? md_right() - 10.0f : md_x0() + md_work_w()) && y >= md_row_y(md_list()) - 4.0f ? 1 : md.mode == MD_EDIT_LIVERY && !md.lv.colors && x > md_x1() - md_side_w() && y < 520.0f ? 2 : 0;
    float h[5][2];
    if (md.mode == MD_EDIT_PLATE && !box && !hit && md_handle_at(h, md_pl_handles(h), x, y) >= 0) md.drag = DRAG_SIZE, md.w0 = md.pl.lay.part[md.pl.part].size, md.grab = 0;
    else if (md.mode == MD_EDIT_PLATE && !box && !hit) { /* (the smallest part under it) */
      float least = 1e9f;
      int at = -1;
      for (int p = 0; p < HUD_PARTS; ++p) {
        float q[4];
        md_part_box(p, q);
        if (x >= q[0] - 6 && x < q[0] + q[2] + 6 && y >= q[1] - 6 && y < q[1] + q[3] + 6 && q[2] * q[3] < least) least = q[2] * q[3], at = p;
      }
      if (at >= 0) md.pl.part = at, md.focus = MB_PART + at, md.grab = 0, md.drag = DRAG_MOVE;
    }
    if (md.mode == MD_EDIT_LIVERY && !box && !hit && x < md_x1() - md_side_w() - 8.0f && y > 196.0f && y < (MDL_BIG ? 572.0f : 526.0f)) {
      const int held = md.lv.side <= LIV_FLAT ? md_handle_at(h, md_lv_handles(h), x, y) : -1, at = held < 0 && md.lv.side <= LIV_FLAT ? md_layer_at(x, y) : -1;
      md.drag = md.lv.side > LIV_FLAT ? DRAG_LOOK : held == 4 ? DRAG_TURN : held >= 0 ? DRAG_SIZE : at >= 0 ? DRAG_MOVE : md.lv.side == LIV_FLAT ? DRAG_VIEW : DRAG_PRESS;
      if (held >= 0) md.w0 = md_layer()->w, md.turn0 = md_layer()->turn, md.grab = 0;
      if (at >= 0) md_lv_select(at), md.focus = MB_TOOL + md.tool;
    }
    return;
  }
  if (md.drag && md.lv.finger2 && (id == md.lv.finger2 || id == md.finger) && phase == TOUCH_MOVED) { /* two fingers: its place, size and turn */
    const liv_layer *l = md_layer();
    float mid[2];
    const float k = md_lv_map(mid), ax = md.lv.qx - md.px, ay = md.lv.qy - md.py, cx = md.lv.qx + md.px, cy = md.lv.qy + md.py;
    if (id == md.finger) md.px = x, md.py = y;
    else md.lv.qx = x, md.lv.qy = y;
    const float bx = md.lv.qx - md.px, by = md.lv.qy - md.py, la = hypotf(ax, ay), lb = hypotf(bx, by);
    if (md.drag == DRAG_VIEW) { /* (none on a picture: the sheet, closer and further off) */
      md.moved = 1;
      if (la > 20 && lb > 20) md_lv_zoom(lb / la, 0.5f * cx, 0.5f * cy), md_lv_pan(0.5f * (md.lv.qx + md.px - cx), 0.5f * (md.lv.qy + md.py - cy));
      return;
    }
    if (!md.moved) md.moved = 1, md_lv_touched(1);
    if (l && la > 20 && lb > 20)
      md_lv_touched(0), md_lv_move(0.5f * k * (md.lv.qx + md.px - cx), -0.5f * k * (md.lv.qy + md.py - cy)), md_lv_put(l->x, l->y, l->w * lb / la, l->turn - (atan2f(by, bx) - atan2f(ay, ax)) / DEG);
    return;
  }
  if (md.drag && md.lv.finger2 && (id == md.lv.finger2 || id == md.finger)) { /* (one of them off: the other goes on) */
    if (id == md.finger) md.finger = md.lv.finger2, md.px = md.lv.qx, md.py = md.lv.qy;
    md.lv.finger2 = NULL;
    if (md.drag != DRAG_VIEW) md.drag = DRAG_MOVE;
    return;
  }
  if (!md.drag || id != md.finger) return;
  if (!md.moved && fabsf(x - md.sx) + fabsf(y - md.sy) > 10.0f) {
    md.moved = 1;
    if ((md.drag == DRAG_MOVE || md.drag == DRAG_SIZE || md.drag == DRAG_TURN) && md.mode == MD_EDIT_LIVERY) md_lv_touched(1); /* (one drag, one step for UNDO) */
  }
  if (phase == TOUCH_MOVED) {
    if (md.drag == DRAG_LOOK) {
      md.lv.yaw = fmodf(md.lv.yaw - 0.45f * (x - md.px), 360.0f), md.lv.pitch += 0.35f * (y - md.py);
      md.lv.pitch = md.lv.pitch > 89.0f ? 89.0f : md.lv.pitch < -30.0f ? -30.0f : md.lv.pitch;
      md.px = x, md.py = y;
      return;
    }
    if (md.drag == DRAG_VIEW && md.moved) md_lv_pan(x - md.px, y - md.py), md.px = x, md.py = y;
    if ((md.drag == DRAG_SIZE || md.drag == DRAG_TURN) && md.moved) { /* (round its middle, from where the press was) */
      const int plate = md.mode == MD_EDIT_PLATE;
      const liv_layer *l = md_layer();
      float q[8], b[4] = { 0 };
      if (plate) md_part_box(md.pl.part, b);
      else if (l) md_layer_box(l, q);
      const float cx = plate ? b[0] + 0.5f * b[2] : 0.25f * (q[0] + q[2] + q[4] + q[6]), cy = plate ? b[1] + 0.5f * b[3] : 0.25f * (q[1] + q[3] + q[5] + q[7]);
      const float size = md.w0 * hypotf(x - cx, y - cy) / fmaxf(hypotf(md.sx - cx, md.sy - cy), 1.0f);
      float turn = md.turn0 - (atan2f(y - cy, x - cx) - atan2f(md.sy - cy, md.sx - cx)) / DEG;
      if (fabsf(turn - 90.0f * roundf(turn / 90.0f)) < 4.0f) turn = 90.0f * roundf(turn / 90.0f); /* (it catches where it is straight) */
      if (plate) md_part_size(md.pl.part, size);
      else if (l) md_lv_touched(0), md_lv_put(l->x, l->y, md.drag == DRAG_SIZE ? size : l->w, md.drag == DRAG_TURN ? fmodf(turn, 360.0f) : l->turn);
    }
    if (md.drag == DRAG_MOVE && md.moved && md.mode == MD_EDIT_LIVERY) {
      float mid[2];
      const float k = md_lv_map(mid);
      md_lv_touched(0), md_lv_move(k * (x - md.px), -k * (y - md.py));
    } else if (md.drag == DRAG_MOVE && md.moved) {
      const float k = 204.0f / MDP_W;
      md_part_put(md.pl.part, md.pl.lay.part[md.pl.part].x + (x - md.px) * k, md.pl.lay.part[md.pl.part].y + (y - md.py) * k, md.pl.lay.part[md.pl.part].size);
    }
    if (md.drag == DRAG_PRESS && md.scroll == 1 && md_rows() && fabsf(y - md.py) >= md_row_step(md_list())) { /* (the list goes with the finger) */
      const int list = md_list(), n = md_lines(list), by = (int)((y - md.py) / md_row_step(list));
      int top = md.top[list] - by;
      top = top > n - md_shown(list) ? n - md_shown(list) : top;
      md.top[list] = top < 0 ? 0 : top, md.py += (float)by * md_row_step(list);
      return;
    }
    if (md.drag == DRAG_PRESS && md.scroll == 3 && fabsf(y - md.py) >= 65.0f) {
      const int by = (int)((y - md.py) / 65.0f);
      md_files_top(md.files.top - by), md.py += 65.0f * (float)by;
      return;
    }
    if (md.drag == DRAG_PRESS && md.scroll == 2 && fabsf(y - md.py) >= 70.0f) {
      const int by = (int)((y - md.py) / 70.0f), most = md.lv.l.n - MDL_ROWS;
      md.lv.ltop -= by, md.lv.ltop = md.lv.ltop > most ? most : md.lv.ltop, md.lv.ltop = md.lv.ltop < 0 ? 0 : md.lv.ltop, md.py += 70.0f * (float)by;
      return;
    }
    if (md.drag == DRAG_MOVE) md.px = x, md.py = y;
    return;
  }
  const int was = md.drag;
  md.drag = DRAG_NONE;
  const int held = md.hold > 24;
  md.hold = md.hold_id = 0;
  if (was != DRAG_PRESS || md.moved || held) return;
  const int hit = md_hit(m, x, y);
  if (md_phone && md.text.on && x >= 172.0f && x < 851.0f && y >= 146.0f && y < 212.0f) md.text.phone = 1, md.focus = MB_TEXT_OK; /* (the field touched) */
  if (hit <= 0) return;
  if (hit < MB_STEP || hit >= MB_STEP + 4) md.focus = hit;
  md_do(m, hit);
  if (hit >= MB_TAB && hit < MB_KEY) md.focus = MB_ROW + md.row[md.tab]; /* (a tab: on to its list) */
}

void menu_mods_file_list(int on) { md_file_list = on; }
int menu_mods_on(const menu_state *m) { return m->screen == MENU_MODS; }
/* the keyboard or a pad (bind.h) while a text is typed: 1 when the key was its */
int menu_mods_type(menu_state *m, int kind, int key) {
  if (m->screen != MENU_MODS || !md.text.on) return 0;
  if (kind != BIND_KEY) {
    if (kind != BIND_PAD || (key != BP_LB && key != BP_RB)) return 0;
    md.keys = 1, md_text_go(md_text_by(key == BP_RB ? 1 : -1));
  } else if (key == 0x40000050 || key == 0x4000004F) md_text_go(md_text_by(key == 0x4000004F ? 1 : -1)); /* (SDLK_LEFT, SDLK_RIGHT) */
  else if (key == 0x4000004A || key == 0x4000004D) md_text_go(key == 0x4000004D ? (int)strlen(md.text.buf) : 0); /* (SDLK_HOME, SDLK_END) */
  else if (key == 13 || key == 0x40000058) md_text_end(1);
  else if (key == 27) md_text_end(0);
  else if (key == 8 || key == 127) md_text_erase(key == 8 ? -1 : 1);
  else return (key >= ' ' && key < 127) || (key >= 0x40000059 && key <= 0x40000063); /* (its letter comes by itself: menu_mods_put) */
  return 1;
}
/* what was typed on the PC's keyboard, in any alphabet, or pasted; 1 a text is being typed */
int menu_mods_put(menu_state *m, const char *text) {
  if (m->screen != MENU_MODS || !md.text.on) return 0;
  if (text) md_text_type(text);
  return 1;
}
/* Android's keyboard: how many letters may be typed on it when one is wanted (once), and what it starts with; then what was typed, NULL when it was put away */
int menu_mods_ask(const char **title, const char **text) {
  md_phone = 1;
  if (!md.text.on || md.text.phone != 1) return 0;
  md.text.phone = 2;
  *title = md.text.title, *text = md.text.buf;
  return S3_LETTERS(md.text.size);
}
void menu_mods_typed(menu_state *m, const char *text) {
  if (m->screen != MENU_MODS || !md.text.on || !md.text.phone) return;
  if (text) snprintf(md.text.buf, sizeof md.text.buf, "%s", text), s3_clean(md.text.buf, md.text.size);
  md_text_end(text != NULL);
}
const char *menu_mods_pick(const char **pack) {
  const char *w = md.want;
  if (w && md.want_for == MB_ADD) *pack = music_at(md.mu)->id;
  md.want = NULL;
  return w;
}
const char *menu_mods_out(void) {
  static char p[1300];
  if (!md.out[0]) return NULL;
  snprintf(p, sizeof p, "%s", md.out);
  memcpy(md.out, md.out2, sizeof md.out), md.out2[0] = 0;
  return p;
}
void menu_mods_file(menu_state *m, const char *path, const char *error) {
  if (m->screen != MENU_MODS || md.text.on) return;
  if (error) md_say(1, "%s", error);
  else if (path && *path) md_file(m, path);
}
void menu_mods_add(menu_state *m, const char *pack, const char *path) { md_song(m, music_find(pack), path); }
/* a song is an .ogg in its pack now, or could not be made one */
void menu_mods_song(menu_state *m, int bad, const char *said) {
  if (m->screen == MENU_MODS) md_said(bad, said);
  else if (bad) fprintf(stderr, "mods: %s\n", said);
  if (m->screen == MENU_MODS && md.mode == MD_EDIT_MUSIC) md_songs_to(md.top[MD_SONGS] + (!bad && md.top[MD_SONGS] == music_at(md.mu)->n - 1)); /* (on to the next one) */
}
/* a file let go over the window: the MODS screen opened for a .f3mod */
void menu_mods_drop(menu_state *m, const char *path) {
  if (m->screen != MENU_MODS && m->screen != MENU_EXTRAS && m->screen != MENU_START && m->screen != MENU_VS_SEL) return;
  if (m->screen != MENU_MODS) {
    if (!s3_is_mod(path)) return;
    md_enter(m);
  }
  md.want_for = MB_IMPORT;
  menu_mods_file(m, path, NULL);
}

/* ---- the picture: the other menus' look (draw_optlist, draw_bindings, draw_viewer): the arcade's letters on dark strips one sees through, a brown box
 * with an orange line under it for what is lit ---- */

#define MD_WHITE 0xFFFFFF
#define MD_ORANGE 0xFF6B0D
#define MD_HEAD 0xFF8C26 /* arrows, and headings where it is dark: on a grey strip they are white */
#define MD_NOTE 0xD9D9D9
#define MD_BODY 2.2f     /* the help's letters; a button's are MD_TEXT */

static int md_dark; /* what is drawn now lies on the top bar or in a box: a dark strip would not show */

static void md_box(float x, float y, float w, float h, unsigned rgb, float a) { hud_ui_rect(x, y, w, h, (float)(rgb >> 16 & 255) / 255.0f, (float)(rgb >> 8 & 255) / 255.0f, (float)(rgb & 255) / 255.0f, a); }
static void md_frame(float x, float y, float w, float h, float t, unsigned rgb) { md_box(x, y, w, t, rgb, 1), md_box(x, y + h - t, w, t, rgb, 1), md_box(x, y + t, t, h - 2 * t, rgb, 1), md_box(x + w - t, y + t, t, h - 2 * t, rgb, 1); }
static void md_line(float x0, float y0, float x1, float y1, float w, unsigned rgb, float a) {
  const float l = hypotf(x1 - x0, y1 - y0), nx = l > 0 ? 0.5f * w * (y1 - y0) / l : 0, ny = l > 0 ? 0.5f * w * (x0 - x1) / l : 0;
  const float r = (float)(rgb >> 16 & 255) / 255.0f, g = (float)(rgb >> 8 & 255) / 255.0f, b = (float)(rgb & 255) / 255.0f;
  hud_ui_tri(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x0 - nx, y0 - ny, r, g, b, a), hud_ui_tri(x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, r, g, b, a);
}
/* one line, the middle of its capitals at y, in the room it has: smaller if need be, then cut off with dots; to: 0 from x on, 1 its middle at x, 2 its
 * end at x */
static void md_text(const char *s, float x, float y, float px, unsigned rgb, float a, float room, int to) {
  char t[400];
  float w = hud_ui_text_width(s, px);
  if (w > room) px *= fmaxf(room / w, 0.78f), w = hud_ui_text_width(s, px);
  if (w > room + 0.5f) {
    snprintf(t, sizeof t, "%.*s...", (int)hud_ui_text_fit(s, px, room - hud_ui_text_width("...", px)), s);
    s = t, w = hud_ui_text_width(s, px);
  }
  hud_ui_text(s, to == 0 ? x : to == 1 ? x - 0.5f * w - 1.4f * px /* (a letter stands right in its place) */ : x - w, y - 3.5f * px, px, (float)(rgb >> 16 & 255) / 255.0f, (float)(rgb >> 8 & 255) / 255.0f, (float)(rgb & 255) / 255.0f, a);
}
/* words over as many lines as they need (at most `most`), w wide, the first one's middle at y: how many there were; draw 0 only counts */
#define MD_STEP(px) (11.0f * (px))
static int md_words(const char *s, float x, float y, float w, float px, unsigned rgb, int most, int draw) {
  int lines = 0;
  for (; *s && lines < most; ++lines) {
    const size_t n = strlen(s), room = hud_ui_text_fit(s, px, w);
    size_t fit = room;
    unsigned c = 0;
    if (room < n) {
      s3_letter(s + room, &c);
      while (fit && s[fit] != ' ' && c < 0x2E80) --fit; /* (a language written without spaces breaks at any letter) */
    }
    if (!fit) fit = room ? room : 1; /* (one word wider than the line: cut anywhere) */
    char line[400];
    snprintf(line, sizeof line, "%.*s%s", (int)fit, s, fit < n && lines == most - 1 ? "..." : ""); /* (dots: there is more than fits) */
    if (draw) md_text(line, x, y + MD_STEP(px) * (float)lines, px, rgb, 1, w + 1.0f, 0);
    for (s += fit; *s == ' ';) ++s;
  }
  return lines;
}
/* the strip under text and rows (k: even and odd rows, 2 under words), and the box round a value or a button; lit: brown, with the orange line */
static void md_strip(float x, float y, float w, float h, int k) { md_box(x, y, w, h, md_dark ? MD_WHITE : 0, md_dark ? 0.16f : k == 2 ? 0.52f : k ? 0.30f : 0.40f); }
static void md_chip(float x, float y, float w, float h, int lit, float a) {
  if (lit) md_box(x, y, w, h, 0x592600, 0.92f * a), md_box(x, y + h - 3.0f, w, 3.0f, MD_ORANGE, a);
  else if (md_dark) md_box(x, y, w, h, 0x8C8C8C, 0.42f * a);
  else md_box(x, y, w, h, 0, 0.5f * a);
}
/* a line of help on its own strip, its middle at x */
static void md_help(const char *s, float x, float y, float room) {
  const float w = fminf(hud_ui_text_width(s, MD_BODY), room - 24.0f);
  md_strip(x - 0.5f * w - 12.0f, y - 14.0f, w + 24.0f, 28.0f, 2), md_text(s, x, y, MD_BODY, MD_NOTE, 1, w + 1.0f, 1);
}
static void md_sign(int sign, float x, float y, float a, int hot) { /* the options' arrows; play, stop (white on an orange button) */
  const float s = 9.0f, r = 1.0f, g = hot ? 1.0f : 0.55f, b = hot ? 1.0f : 0.15f;
  if (sign == SIGN_LEFT) hud_ui_tri(x - s, y, x + s, y - s, x + s, y + s, r, g, b, a);
  if (sign == SIGN_RIGHT) hud_ui_tri(x + s, y, x - s, y - s, x - s, y + s, r, g, b, a);
  if (sign == SIGN_UP) hud_ui_tri(x, y - s, x - s, y + s, x + s, y + s, r, g, b, a);
  if (sign == SIGN_DOWN) hud_ui_tri(x, y + s, x - s, y - s, x + s, y - s, r, g, b, a);
  if (sign == SIGN_PLAY) hud_ui_tri(x + 11.0f, y, x - 8.0f, y - 11.0f, x - 8.0f, y + 11.0f, r, g, b, a);
  if (sign == SIGN_STOP) hud_ui_rect(x - s, y - s, 2.0f * s, 2.0f * s, r, g, b, a);
}
static const char *md_time(int secs) { /* 4:12, "" not known */
  static char t[16];
  if (secs <= 0 || secs > 86400) return "";
  snprintf(t, sizeof t, "%d:%02d", secs / 60, secs % 60);
  return t;
}
static void md_pack_line(const music_pack *mp, char *out, size_t n) { /* 6 SONGS, 26 MINUTES */
  int secs = 0, all = mp->n > 0;
  for (int i = 0; i < mp->n; ++i) secs += mp->song[i].secs, all &= mp->song[i].secs > 0 && mp->song[i].secs <= 86400;
  const int k = snprintf(out, n, "%d SONG%s", mp->n, mp->n == 1 ? "" : "S"), min = (secs + 30) / 60;
  if (all && min > 0) snprintf(out + k, n - (size_t)k, ", %d MINUTE%s", min, min == 1 ? "" : "S");
}
static void md_cover(int pack, float x, float y, float side) { /* (pack -1: a new one's) */
  const uint32_t tex = pack >= 0 ? music_cover(pack) : 0;
  const float q[8] = { x, y, x + side, y, x + side, y + side, x, y + side };
  if (tex) hud_ui_picture(tex, q, 1, 1, 1, 1, NULL, 0);
  else md_box(x, y, side, side, 0, 0.6f), md_text(side < 100.0f ? "BGM" : "NO COVER", x + 0.5f * side, y + 0.5f * side, side < 100.0f ? 2.0f : 2.4f, MD_NOTE, 0.7f, side - 4.0f, 1);
}
/* a list's row: darker and lighter in turn; the chosen one brown, with the bar at its left and the line under it */
static void md_strip_row(float x, float y, float w, float h, int k, int on) {
  md_strip(x, y, w, h, k & 1);
  if (on) md_box(x, y, w, h, 0x8A3C00, 0.62f), md_box(x, y, 6.0f, h, MD_ORANGE, 1), md_box(x, y + h - 2.0f, w, 2.0f, MD_ORANGE, 0.85f);
}

static void md_draw_button(const menu_state *m, const md_btn *q) {
  const float x = q->x, y = q->y, w = q->w, h = q->h, cy = y + 0.5f * h, dim = q->dim ? 0.45f : 1.0f;
  const int was = md_dark;
  if (y < 126.0f) md_dark = 1; /* (on the top bar) */
  switch (q->look) {
  case BT_ROW: {
    const int i = q->id - MB_ROW, tab = md.tab, fresh = i >= md_count(tab);
    const float tx = x + (tab == MD_MUSIC ? 92.0f : 138.0f);
    md_strip_row(x, y, w, h, i, q->on);
    char sub[100] = "";
    float right = x + w - 12.0f;
    if (fresh) {
      md_text("+", x + 0.5f * (tx - x), cy, 5.0f, MD_HEAD, 1, 40.0f, 1);
      if (tab == MD_LIVERIES) snprintf(sub, sizeof sub, md.lv.n >= LIV_SLOTS ? "All %d places are taken" : "%d of %d places free", LIV_SLOTS - (md.lv.n < LIV_SLOTS ? md.lv.n : 0), LIV_SLOTS);
      else snprintf(sub, sizeof sub, "%s", tab == MD_PLATES ? "A plain one or your picture" : "From your own songs");
    } else {
      if (tab == MD_LIVERIES && md.lv.maker[i][0]) snprintf(sub, sizeof sub, "by %s", md.lv.maker[i]);
      if (tab == MD_PLATES && !i) snprintf(sub, sizeof sub, "The game's own");
      for (int k = 0; tab == MD_PLATES && i && k < 12; ++k)
        if (md.thumb[k].maker[0] && !strcmp(md.thumb[k].file, hud_plate_file(i - 1))) snprintf(sub, sizeof sub, "by %s", md.thumb[k].maker);
      if (tab == MD_MUSIC) md_cover(i, x + 14.0f, cy - 32.0f, 64.0f), snprintf(sub, sizeof sub, "%d song%s", music_at(i)->n, music_at(i)->n == 1 ? "" : "s");
      if (md_in_use(m, tab, i)) md_chip(right - 74.0f, cy - 15.0f, 74.0f, 30.0f, 1, 1), md_text("IN USE", right - 37.0f, cy - 1.0f, 1.9f, MD_WHITE, 1, 70.0f, 1), right -= 82.0f;
      if (tab == MD_LIVERIES && md.lv.locked[i]) md_chip(right - 74.0f, cy - 15.0f, 74.0f, 30.0f, 0, 1), md_text("LOCKED", right - 37.0f, cy - 1.0f, 1.9f, MD_WHITE, 1, 70.0f, 1), right -= 82.0f;
    }
    md_text(q->text, tx, sub[0] ? cy - 12.0f : cy, MD_TEXT, MD_WHITE, 1, right - tx, 0);
    if (sub[0]) md_text(sub, tx, cy + 14.0f, 1.9f, MD_NOTE, 1, right - tx, 0);
    break;
  }
  case BT_TAB:
    hud_ui_button(x, y, w, h, q->on || (md.keys && q->id == md.focus));
    md_text(q->text, x + 0.5f * w, cy, MD_TEXT, MD_WHITE, 1, w - 8.0f, 1);
    break;
  case BT_LAYER: {
    const liv_layer *l = &md.lv.l.layer[q->id - MB_LAYER];
    float aspect = 1;
    md_strip_row(x, y, w, h, q->id - MB_LAYER, q->on);
    const uint32_t tex = liv_pic(l->pic, &aspect);
    const float k = 48.0f / fmaxf(1.0f, aspect), hw = 0.5f * k, hh = 0.5f * k * aspect, cx = x + 36.0f, uv[4] = { 0, 1, 1, 0 };
    const float p[8] = { cx - hw, cy - hh, cx + hw, cy - hh, cx + hw, cy + hh, cx - hw, cy + hh };
    if (tex) hud_ui_picture(tex, p, 1, 1, 1, 1, uv, 1);
    static const char *const SIDE[LIV_SIDES] = { "LEFT", "RIGHT", "TOP", "FRONT", "REAR", "ALL SIDES" };
    const float room = w - 76.0f - (q->on && md.lv.l.n > 1 ? 88.0f : 0.0f);
    md_text(q->text, x + 70.0f, cy - 12.0f, 2.1f, MD_WHITE, 1, room, 0), md_text(SIDE[l->side], x + 70.0f, cy + 13.0f, 1.8f, MD_NOTE, 1, room, 0);
    break;
  }
  case BT_SONG: {
    const music_song *o = &music_at(md.mu)->song[q->id - MB_ROW];
    char t[32];
    if (o->loud) snprintf(t, sizeof t, "%+d dB   %s", o->loud, md_time(o->secs));
    else snprintf(t, sizeof t, "%s", md_time(o->secs));
    const float right = x + w - (q->on && md_count(MD_SONGS) > 1 ? 138.0f : 16.0f), tw = hud_ui_text_width(t, MD_BODY);
    md_strip_row(x, y, w, h, q->id, q->on);
    md_text(q->text, x + 18.0f, cy, MD_TEXT, MD_WHITE, 1, right - tw - x - 32.0f, 0), md_text(t, right, cy, MD_BODY, MD_WHITE, 1, tw + 1.0f, 2);
    break;
  }
  case BT_FILE:
    md_strip_row(x, y, w, h, q->id, q->on), md_text(q->text, x + 18.0f, cy, MD_TEXT, MD_WHITE, 1, w - 32.0f, 0);
    break;
  case BT_COLOR: {
    const int f = MD_FILL[q->id - MB_COLOR].rgb;
    md_chip(x, y, w, h, q->on, 1);
    md_box(x + 12.0f, cy - 15.0f, 30.0f, 30.0f, MD_WHITE, 1), md_box(x + 14.0f, cy - 13.0f, 26.0f, 26.0f, f ? (unsigned)f & 0xFFFFFF : 0x9CA0A6, 1);
    if (!f) md_line(x + 14.0f, cy + 13.0f, x + 40.0f, cy - 13.0f, 3.0f, MD_ORANGE, 1);
    md_text(q->text, x + 52.0f, cy, 2.1f, MD_WHITE, 1, w - 56.0f, 0);
    break;
  }
  case BT_FIELD: {
    const s3_info *info = md.mode == MD_EDIT_MUSIC ? &music_at(md.mu)->info : md.mode == MD_EDIT_LIVERY ? &md.lv.l.info : &md.info;
    const char *v = q->id == MB_NAME ? info->name : q->id == MB_MAKER ? info->maker : info->note;
    md_strip(x, y, w, h, 0), md_text(q->text, x + 16.0f, cy, MD_BODY, MD_HEAD, 1, 100.0f, 0);
    md_text(*v ? v : "Nothing yet", x + 122.0f, cy, MD_TEXT, MD_WHITE, *v ? 1 : 0.55f, w - 172.0f, 0), md_sign(SIGN_RIGHT, x + w - 26.0f, cy, 1, 0);
    break;
  }
  default: {
    if (q->id == MB_LOUDER) {
      const float tw = MD_LOUD_W - 2.0f * w, mid = x - 0.5f * tw;
      char t[16];
      snprintf(t, sizeof t, "%+d dB", music_at(md.mu)->song[md.row[MD_SONGS]].loud);
      md_strip(x - tw, y, tw, h, 2), md_text("LOUDNESS", mid, cy - 14.0f, 1.6f, MD_NOTE, 1, tw - 2.0f, 1), md_text(t[1] == '0' ? "0 dB" : t, mid, cy + 11.0f, MD_BODY, MD_WHITE, 1, tw - 2.0f, 1);
    }
    const int swatch = q->id == MB_FILL && !md.lv.colors, order = q->sign == SIGN_UP || q->sign == SIGN_DOWN;
    const int hot = q->on || (md.keys && q->id == md.focus);
    if (q->look == BT_RED && !hot) hud_ui_rrect(x, y, w, h, 12.0f, 0.55f, 0.05f, 0.08f, q->dim ? 0.5f : 0.9f);
    if (!order || q->text[0] || hot) hud_ui_button_fade(x, y, w, h, hot, q->dim ? 0.55f : 1.0f); /* (a row's arrows lie on the row) */
    const int key = q->id >= MB_KEY && q->id < MB_PART;
    const float iw = !q->text[0] ? 0.0f : q->sign ? 28.0f : swatch ? 34.0f : 0.0f, px = key ? 3.2f : MD_TEXT, room = w - iw - 10.0f, tw = hud_ui_text_width(q->text, px);
    const float at = x + 0.5f * (w - iw - fminf(tw, room)) - (q->sign || swatch ? 0.0f : 1.4f * px);
    if (swatch) md_box(at, cy - 13.0f, 26.0f, 26.0f, MD_WHITE, 1), md_box(at + 2.0f, cy - 11.0f, 22.0f, 22.0f, md.lv.l.fill ? (unsigned)md.lv.l.fill & 0xFFFFFF : 0x9CA0A6, 1);
    else md_sign(q->sign, q->text[0] ? at + 9.0f : x + 0.5f * w, cy, dim, hot);
    const char *gap = strchr(q->text, ' ');
    if (tw > room && gap && h > 50.0f && !iw) { /* (two words over each other rather than small) */
      char one[64];
      const char *last = strrchr(q->text, ' ');
      snprintf(one, sizeof one, "%.*s", (int)(last - q->text), q->text);
      md_text(one, x + 0.5f * w, cy - 13.0f, 2.2f, MD_WHITE, dim, w - 4.0f, 1), md_text(last + 1, x + 0.5f * w, cy + 13.0f, 2.2f, MD_WHITE, dim, w - 4.0f, 1);
    } else if (q->text[0]) md_text(q->text, at + iw, cy, px, MD_WHITE, dim, room + 1.0f, 0);
  }
  }
  md_dark = was;
}
static void md_draw_buttons(const menu_state *m) {
  md_btn b[MD_BTNS];
  const int n = md_build(m, b);
  for (int pass = 0; pass < 3; ++pass) /* (a row's arrows after it, the frame over all) */
    for (int i = 0; i < n; ++i) {
      if (pass < 2 && ((b[i].id == MB_UP || b[i].id == MB_DOWN) == pass)) md_draw_button(m, &b[i]);
      if (pass == 2 && md.keys && b[i].id == md.focus && (b[i].look > BT_TAB || b[i].look == BT_ROW)) md_frame(b[i].x - 5.0f, b[i].y - 5.0f, b[i].w + 10.0f, b[i].h + 10.0f, 2.0f, 0), md_frame(b[i].x - 3.0f, b[i].y - 3.0f, b[i].w + 6.0f, b[i].h + 6.0f, 4.0f, MD_HEAD);
    }
}
/* the bar's title, with the red light round it the arcade's have */
static void md_title(const char *s, float room) {
  float size = 36.0f, w = hud_ui_label_width(s, size);
  char t[S3_TEXT(32) + 4];
  if (w > room) size *= fmaxf(room / w, 0.7f), w = hud_ui_label_width(s, size);
  snprintf(t, sizeof t, "%s", s);
  if (w > room) { /* (as many letters as there is room for, and dots) */
    unsigned c;
    const char *end = s;
    for (int n = (int)((float)s3_letters(s) * room / w) - 2; n > 0 && *end; --n) end = s3_letter(end, &c);
    snprintf(t, sizeof t, "%.*s...", (int)(end - s), s);
  }
  for (int ring = 3; ring > 0; --ring)
    for (int i = 0; i < 12; ++i) hud_ui_label(t, md_x0() + 2.1f * (float)ring * cosf((float)i * 0.5236f), 64.0f + 2.1f * (float)ring * sinf((float)i * 0.5236f), size, 0xFF2020, ring == 1 ? 0.30f : ring == 2 ? 0.13f : 0.07f);
  hud_ui_label(t, md_x0(), 64.0f, size, MD_WHITE, 1);
}
/* a list's bar, as the options have it: the whole list dark, the part shown lit */
static void md_scroll_bar(float x, float y, float h, int first, int shown, int all) {
  md_box(x, y, 12.0f, h, 0, 0.45f), md_box(x, y + h * (float)first / (float)all, 12.0f, h * (float)shown / (float)all, MD_ORANGE, 0.95f);
}

/* the livery editor's: the sheet, the chosen picture's edge, the words */
/* a picture's frame, the part of it over the car: a large one goes far past it */
static void md_frame_line(const float *p, const float *q, float w, unsigned rgb, float a) {
  const float d[2] = { q[0] - p[0], q[1] - p[1] }, lo[2] = { MDL_X - 0.5f * MDL_W, MDL_Y - 0.5f * MDL_H }, hi[2] = { MDL_X + 0.5f * MDL_W, MDL_Y + 0.5f * MDL_H };
  float t0 = 0, t1 = 1;
  for (int k = 0; k < 2; ++k) {
    if (fabsf(d[k]) < 0.01f) {
      if (p[k] < lo[k] || p[k] > hi[k]) return;
      continue;
    }
    const float a0 = (lo[k] - p[k]) / d[k], a1 = (hi[k] - p[k]) / d[k];
    t0 = fmaxf(t0, fminf(a0, a1)), t1 = fminf(t1, fmaxf(a0, a1));
  }
  if (t0 < t1) md_line(p[0] + t0 * d[0], p[1] + t0 * d[1], p[0] + t1 * d[0], p[1] + t1 * d[1], w, rgb, a);
}
/* what the thing chosen is held by: the corners' squares, the round knob */
static void md_draw_handles(float h[5][2], int n) {
  const float r = hud_style() == HUD_STYLE_TOUCH ? 10.0f : 7.0f;
  const unsigned rgb = md.grab ? MD_HEAD : MD_WHITE;
  for (int i = 0; i < n && i < 4; ++i) md_box(h[i][0] - r - 2.0f, h[i][1] - r - 2.0f, 2.0f * r + 4.0f, 2.0f * r + 4.0f, 0, 1), md_box(h[i][0] - r, h[i][1] - r, 2.0f * r, 2.0f * r, rgb, 1);
  if (n < 5) return;
  const float x = h[4][0], y = h[4][1];
  hud_ui_rrect(x - r - 3.0f, y - r - 3.0f, 2.0f * r + 6.0f, 2.0f * r + 6.0f, r + 3.0f, 0, 0, 0, 1);
  hud_ui_rrect(x - r - 1.0f, y - r - 1.0f, 2.0f * r + 2.0f, 2.0f * r + 2.0f, r + 1.0f, (float)(MD_ORANGE >> 16 & 255) / 255.0f, (float)(MD_ORANGE >> 8 & 255) / 255.0f, (float)(MD_ORANGE & 255) / 255.0f, 1);
}
static void draw_md_livery(void) {
  if (md.lv.side == LIV_FLAT) { /* the sheet, the part of it in view */
    const float clip[4] = { MDL_X - 0.5f * MDL_W, MDL_Y - 0.5f * MDL_H - 6.0f, MDL_X + 0.5f * MDL_W, MDL_Y + 0.5f * MDL_H + 6.0f };
    float mid[2];
    const float k = md_lv_map(mid);
    md_box(clip[0], clip[1], MDL_W, clip[3] - clip[1], 0, 1), md_strip(clip[0], clip[1], MDL_W, clip[3] - clip[1], 2);
    liv_edit_draw(mid, k, MDL_X, MDL_Y, clip);
  }
  const liv_layer *l = md_layer();
  if (l && md_layer_here(l)) {
    float q[8], h[5][2];
    md_layer_box(l, q);
    for (int i = 0; i < 4; ++i) {
      const float *a = q + 2 * i, *b = q + 2 * ((i + 1) % 4);
      md_frame_line(a, b, 5.0f, 0, 0.55f), md_frame_line(a, b, 2.5f, md.grab ? MD_HEAD : MD_WHITE, 1);
    }
    md_draw_handles(h, md_lv_handles(h));
  }
  static const char *const GRAB[4] = { "The arrows move it, the right stick sizes and turns it. OK when done", "The arrows make it larger or smaller. OK when done", "The arrows turn it. OK when done", "The arrows change how much the paint shows through. OK when done" };
  const char *help = md.lv.bake == 2 ? "Reading its pictures" : !md.lv.l.n ? "+ ADD A PICTURE to start. One with a see-through background, a .png, fits best" : md.grab ? GRAB[md.tool] : md.lv.side > LIV_FLAT ? "Drag to turn the car"
                     : l && l->side == LIV_FLAT ? "This picture covers the whole car. FADE lets the paint show through"
                     : md.lv.side == LIV_FLAT ? (hud_style() == HUD_STYLE_TOUCH ? "Drag a picture to any panel. Two fingers, or UV again: closer" : "Drag a picture to any panel. The wheel, or UV again: closer")
                                              : "Drag it to move it. The squares size it, the round knob turns it";
  md_help(help, MDL_X, MDL_BIG ? 580.0f : l ? 510.0f : 556.0f, md_work_w());
  const float px = md_x1() - md_side_w(), pw = md_side_w();
  char n[24];
  snprintf(n, sizeof n, "%d OF %d", md.lv.l.n, LIV_LAYERS);
  md_strip(px, MD_T, pw, 28.0f, 2), md_text(md.lv.colors ? "BODY COLOUR" : "PICTURES", px + 10.0f, 148.0f, 2.2f, MD_WHITE, 1, pw, 0);
  if (!md.lv.colors) md_text(n, px + pw - 10.0f, 148.0f, MD_BODY, MD_NOTE, 1, pw, 2);
  if (!md.lv.colors) md_strip(px, 602.0f, 0.45f * pw - 5.0f, MD_BTN_H, 2), md_text("BODY COLOUR", px + 0.225f * pw - 2.0f, 633.0f, MD_BODY, MD_WHITE, 1, 0.45f * pw - 12.0f, 1);
  if (!md.lv.colors && md.lv.l.n > MDL_ROWS) md_scroll_bar(md_x1() + 4.0f, 166.0f, 70.0f * MDL_ROWS - 6.0f, md.lv.ltop, MDL_ROWS, md.lv.l.n);
}

/* a tab's right side: what the row chosen is. The car, the plate and the buttons are drawn elsewhere */
static void draw_md_right(const menu_state *m) {
  const int tab = md.tab, row = md.row[tab];
  const float x = md_right(), w = md_x1() - x, half = 0.5f * w + 10.0f;
  char t[300];
  if (md_new_row()) {
    static const char *const OWN[2] = { "Save the template, paint on it in any program, then add your picture here.", "Save the template, draw over it in any program, then add your picture here." };
    if (tab == MD_MUSIC) {
      md_cover(-1, x, MD_T, 158.0f);
      md_strip(x, 310.0f, w, 214.0f, 2), md_text("NEW PACK", x + 16.0f, 338.0f, 3.2f, MD_WHITE, 1, w, 0);
      md_words("Your own songs for the races, up to 60 in a pack: " MUSIC_WORDS, x + 16.0f, 378.0f, w - 32.0f, MD_BODY, MD_NOTE, 4, 1);
      md_words("It plays in races. LAN and online versus have the arcade's music.", x + 16.0f, 482.0f, w - 32.0f, MD_BODY, MD_NOTE, 2, 1);
    } else if (tab == MD_LIVERIES && md.lv.n >= LIV_SLOTS) {
      md_strip(x, 474.0f, w, 114.0f, 2), md_text("ALL PLACES ARE TAKEN", x + 16.0f, 502.0f, 3.0f, MD_WHITE, 1, w - 32.0f, 0);
      snprintf(t, sizeof t, "A car has room for %d liveries. Delete one to make another.", LIV_SLOTS);
      md_words(t, x + 16.0f, 538.0f, w - 32.0f, MD_BODY, MD_NOTE, 2, 1);
    } else {
      const int lv = tab == MD_LIVERIES;
      const float one = half - 12.0f, two = w - half;
      md_strip(x, 400.0f, one, 124.0f, 2), md_strip(x + half, 400.0f, two, 124.0f, 2);
      md_text(lv ? "DESIGN IT HERE" : "START WITH A PLAIN ONE", x + 12.0f, 422.0f, MD_TEXT, MD_WHITE, 1, one - 20.0f, 0), md_text(lv ? "PAINT IT YOURSELF" : "USE YOUR OWN PICTURE", x + half + 12.0f, 422.0f, MD_TEXT, MD_WHITE, 1, two - 20.0f, 0);
      md_words(lv ? "Put your pictures on the car and move them where you want them." : "A dark plate, to move the parts on.", x + 12.0f, 450.0f, one - 20.0f, 1.8f, MD_NOTE, 4, 1);
      md_words(OWN[!lv], x + half + 12.0f, 450.0f, two - 20.0f, 1.8f, MD_NOTE, 4, 1);
    }
    return;
  }
  const s3_info *info = &md.info;
  char words[480];
  snprintf(words, sizeof words, "%s%s%s%s", info->maker[0] ? "by " : "", info->maker, info->maker[0] && info->note[0] ? ". " : "", info->note);
  if (tab == MD_MUSIC) {
    const music_pack *mp = music_at(row);
    const float tx = x + 174.0f, tw = md_x1() - tx - 10.0f;
    md_strip(x + 158.0f, MD_T, w - 158.0f, 158.0f, 2), md_cover(row, x, MD_T, 158.0f);
    md_entry(tab, row, t, sizeof t), md_text(t, tx, MD_T + 24.0f, 3.2f, MD_WHITE, 1, tw, 0);
    md_words(words, tx, MD_T + 58.0f, tw, 1.9f, MD_NOTE, 2, 1);
    md_pack_line(mp, t, sizeof t), md_text(t, tx, MD_T + 110.0f, 2.2f, MD_WHITE, 1, tw, 0);
    md_text("Plays in races. Versus has the arcade's music.", tx, MD_T + 137.0f, 1.9f, MD_NOTE, 1, tw, 0);
    for (int i = 0; i < mp->n && i < (mp->n > 5 ? 4 : 5); ++i) {
      const float y = 306.0f + 57.0f * (float)i;
      const char *s = md_time(mp->song[i].secs);
      const float sw = hud_ui_text_width(s, MD_BODY);
      md_strip_row(x + 60.0f, y, w - 60.0f, 53.0f, i, md.listen == i + 1);
      md_text(mp->song[i].title, x + 78.0f, y + 26.5f, 2.2f, MD_WHITE, 1, w - 118.0f - sw, 0), md_text(s, x + w - 16.0f, y + 26.5f, MD_BODY, MD_WHITE, 1, 100.0f, 2);
    }
    if (!mp->n) md_help(music_waiting(row, -1, NULL, NULL) ? "Its songs are being converted: EDIT shows how far." : "No song in it yet. EDIT adds them.", x + 0.5f * w, 334.0f, w);
    return;
  }
  /* the name, who made it and the words, up from the buttons */
  const char *last = tab == MD_LIVERIES ? "Only you see it. Others see your car's own paint." : "At the bottom right in a race.", *warn = "";
  if (tab == MD_LIVERIES && md.lv.own >= 0 && app_livery_kit(md_car(m)->pack, m->aero[md.lv.mk][md_slot(&m->own[md.lv.own])])) warn = "This car's body kit shows no livery.";
  else if (tab == MD_LIVERIES && md.lv.locked[row]) warn = "Locked: it stays as its maker made it.";
  const float in = w - 32.0f, step = MD_STEP(MD_BODY);
  const int n = md_words(words, 0, 0, in, MD_BODY, 0, 3, 0);
  float y = 594.0f - 18.0f - step * (float)(n + (*warn != 0)) - 36.0f; /* the name's middle */
  md_strip(x, y - 24.0f, w, 594.0f - y + 24.0f, 2);
  md_entry(tab, row, t, sizeof t);
  md_text(tab == MD_PLATES && info->name[0] ? info->name : t, x + 16.0f, y, 3.2f, MD_WHITE, 1, in, 0), y += 36.0f;
  md_words(words, x + 16.0f, y, in, MD_BODY, MD_WHITE, 3, 1), y += step * (float)n;
  if (*warn) md_text(warn, x + 16.0f, y, MD_BODY, 0xFFC080, 1, in, 0), y += step;
  md_text(last, x + 16.0f, y, 1.9f, MD_NOTE, 1, in, 0);
}

static void draw_mods(const menu_state *m, int clock, int bars, void (*draw3d)(void *), void *ctx, float screen_w, float screen_h) {
  const float x0 = md_x0(), x1 = md_x1();
  draw_back(ID.bg, clock % 600, 1);
  anm_draw(ID.line, clock % anm_frames(ID.line), 1);
  /* the arcade's bars, without its clock, a little further out for the room between them */
  anm_draw_ex(ID.bottom, bars, 1, 0, 19.0f, NULL, 0);
  if (hud_style() != HUD_STYLE_TOUCH && bottom_kind > BK_NONE && bottom_kind < BK_COUNT && bottom_anim[bottom_kind] >= 0) anm_draw_ex(bottom_anim[bottom_kind], bars ? bars : bottom_clock % 160, 1, 0, 19.0f, NULL, 0);
  static const int OFF[6] = { T_TIME_DOT1, T_TIME_DOT2, T_TIME_DOT3, JID(0x1ab5), 0x778, 0x627 }; /* (the dots, the title's place, the clock and its TIME) */
  anm_swap none[6];
  for (int i = 0; i < 6; ++i) none[i] = (anm_swap){ anm_sprite(OFF[i]), -1 };
  anm_draw_ex(ID.top, bars, 1, 0, -7.0f, none, 6);

  /* what is under a box that asks is drawn as if there were none */
  const int text = md.text.on, sure = md.sure, card = md.card, keys = md.keys, files = md.files.on, box = text || sure || card || files;
  if (box) md.text.on = md.sure = md.card = md.files.on = md.keys = 0;
  hud_ui_begin(screen_w, screen_h);
  char file[300];
  if (md.mode == MD_EDIT_PLATE) snprintf(file, sizeof file, "%s", hud_plate_file(md.pl.i)), md_file_name(file);
  const char *title = md.mode == MD_EDIT_PLATE ? md.info.name : md.mode == MD_EDIT_MUSIC ? music_at(md.mu)->info.name : md.mode == MD_EDIT_LIVERY ? md.lv.l.info.name : "Mods";
  md_title(title[0] ? title : md.mode == MD_EDIT_PLATE ? file : "No name", x1 - x0 - 430.0f);
  if (md.mode == MD_EDIT_LIVERY) {
    if (draw3d && md.lv.side != LIV_FLAT) hud_ui_end(), draw3d(ctx), hud_ui_begin(screen_w, screen_h);
    draw_md_livery();
    md_draw_buttons(m);
  } else if (md.mode == MD_EDIT_PLATE) {
    hud_ui_end();
    hud_plate_draw(md.pic, &md.pl.lay, MDP_X, MDP_Y, MDP_W, screen_w, screen_h);
    hud_ui_begin(screen_w, screen_h);
    for (int p = 0; p < HUD_PARTS; ++p) {
      float q[4];
      const int on = p == md.pl.part;
      md_part_box(p, q);
      if (md.pl.lay.part[p].off && !on) continue;
      if (on) md_frame(q[0] - 2.0f, q[1] - 2.0f, q[2] + 4.0f, q[3] + 4.0f, 5.0f, 0);
      md_frame(q[0], q[1], q[2], q[3], on ? 3.0f : 1.5f, on ? MD_HEAD : 0xB0B0B0);
    }
    float h[5][2];
    if (!md.pl.lay.part[md.pl.part].off) md_draw_handles(h, md_pl_handles(h));
    md_help(md.grab ? (md.tool ? "The arrows make it larger or smaller. OK when done" : "The arrows move it. OK when done") : "Drag a part to move it, a square to size it", 512.0f, 508.0f, x1 - x0);
    md_draw_buttons(m);
  } else {
    const int list = md_list(), songs = list == MD_SONGS, lines = md_lines(list), shown = md_shown(list);
    if (songs) {
      const music_pack *mp = music_at(md.mu);
      const float px = x1 - md_side_w();
      char t[64];
      md_cover(md.mu, px, MD_T, md_side_w());
      md_pack_line(mp, t, sizeof t);
      const float y = MD_T + md_side_w() + 78.0f, pw = md_side_w();
      const int of = music_waiting(md.mu, -1, NULL, NULL);
      char now[64];
      snprintf(now, sizeof now, "CONVERTING %d SONG%s", of, of > 1 ? "S" : "");
      md_strip(px, y, pw, 664.0f - y, 2), md_text(of ? now : t, px + 12.0f, y + 18.0f, 2.2f, MD_WHITE, 1, pw - 24.0f, 0);
      md_words(of ? "You can add more meanwhile, or race. They come in in the order you added them." : "Plays in races. LAN and online versus have the arcade's music. Changes are kept at once.", px + 12.0f, y + 43.0f, pw - 20.0f, 1.8f, MD_NOTE, 4, 1);
      for (int i = md.top[list] > mp->n ? md.top[list] : mp->n; i < lines && i < md.top[list] + shown; ++i) { /* (the ones on their way: a bar that fills under the title) */
        const float y = md_row_y(list) + md_row_step(list) * (float)(i - md.top[list]), h = md_row_step(list) - 5.0f, w = md_work_w();
        const char *title = "";
        float part = 0;
        music_waiting(md.mu, i - mp->n, &title, &part);
        snprintf(t, sizeof t, part > 0 ? "%d%%" : "WAITING", (int)(100.0f * part));
        md_strip_row(x0, y, w, h, i, 0);
        md_text(title, x0 + 16.0f, y + 21.0f, MD_TEXT, MD_WHITE, 0.75f, w - 130.0f, 0), md_text(t, x0 + w - 16.0f, y + 21.0f, MD_BODY, MD_WHITE, 1, 100.0f, 2);
        md_box(x0 + 16.0f, y + h - 17.0f, w - 32.0f, 8.0f, 0, 0.55f), md_box(x0 + 16.0f, y + h - 17.0f, (w - 32.0f) * part, 8.0f, MD_ORANGE, 1);
      }
      if (!lines) {
        const float w = md_work_w() - 14.0f;
        md_strip(x0, MD_T, w, 138.0f, 2), md_text("NO SONGS YET", x0 + 16.0f, MD_T + 28.0f, 3.2f, MD_WHITE, 1, w, 0);
        md_words("Add your own, many at once if you like: " MUSIC_WORDS, x0 + 16.0f, MD_T + 66.0f, w - 32.0f, MD_BODY, MD_NOTE, 3, 1);
      }
    } else {
      if (list == MD_LIVERIES) {
        const float room = md_list_w() - hud_ui_text_width("CHANGE CAR", MD_TEXT) - (md_wide() > 60.0f ? 38.0f : 28.0f) - 9.0f;
        md_strip(x0, MD_T, room, MD_BTN_H, 2), md_text(md.lv.own >= 0 ? "FROM YOUR GARAGE" : "ANY CAR OF THIS MODEL", x0 + 10.0f, MD_T + 18.0f, 1.9f, MD_NOTE, 1, room - 14.0f, 0);
        char car[96], *code;
        snprintf(car, sizeof car, "%s", md_car_name());
        if (hud_ui_text_width(car, MD_TEXT) * 0.78f > room - 14.0f && (code = strstr(car, " ["))) *code = 0; /* (without its [JZA80]) */
        md_text(car, x0 + 10.0f, MD_T + 43.0f, MD_TEXT, MD_WHITE, 1, room - 14.0f, 0);
      }
      draw_md_right(m);
    }
    md_draw_buttons(m);
    if (lines > shown) md_scroll_bar(songs ? x0 + md_work_w() + 5.0f : x0 + md_list_w() + 6.0f, md_row_y(list), md_row_step(list) * (float)shown - 7.0f, md.top[list], shown, lines);
    hud_ui_end();
    if (list == MD_LIVERIES && draw3d) draw3d(ctx);
    if (list == MD_PLATES) {
      hud_plate_layout l;
      const int row = md.row[list], fresh = md_new_row();
      for (int i = md.top[list]; i < md_count(list) && i < md.top[list] + shown; ++i) {
        const uint32_t tex = i ? md_thumb(i - 1) : 0;
        hud_plate_layout_of(i - 1, &l);
        if (!i || tex) hud_plate_draw(tex, &l, x0 + 14.0f, MD_T + md_row_step(list) * (float)(i - md.top[list]) + 20.0f, 111.0f, screen_w, screen_h);
      }
      const float w = fminf(x1 - md_right(), 640.0f);
      hud_plate_layout_of(fresh ? -1 : row - 1, &l);
      if (fresh || !row || md.pic) hud_plate_draw(fresh ? 0 : row ? md.pic : 0, &l, md_right() + 0.5f * (x1 - md_right() - w), 270.0f - 0.157f * w, w, screen_w, screen_h);
    }
    hud_ui_begin(screen_w, screen_h);
  }
  if (box) {
    md.text.on = text, md.sure = sure, md.card = card, md.files.on = files, md.keys = keys;
    md_box(-700.0f, -100.0f, 2424.0f, 968.0f, 0, 0.45f);
    const float y = text || files ? 92.0f : card ? 186.0f : 282.0f, bx = text || files ? 146.0f : card ? 176.0f : 220.0f, h = files || (text && !md.text.phone) ? 552.0f : text ? 212.0f : card ? 388.0f : 228.0f;
    hud_ui_rrect(bx, y, 1024.0f - 2.0f * bx, h, 10.0f, 0.07f, 0.07f, 0.07f, 0.88f);
    md_dark = 1;
    if (text) {
      char t[S3_TEXT(120) + 2];
      snprintf(t, sizeof t, "%.*s", md.text.at, md.text.buf);
      const float at = 186.0f + (*t ? hud_ui_text_width(t, 3.0f) + 1.5f : -5.0f); /* (in the gap between two letters) */
      md_text(md.text.title, 172.0f, 124.0f, 3.0f, MD_HEAD, 1, 480.0f, 0);
      md_chip(172.0f, 146.0f, 679.0f, 66.0f, 1, 1);
      if (hud_ui_text_width(md.text.buf, 3.0f) < 636.0f) {
        md_text(md.text.buf, 186.0f, 178.0f, 3.0f, MD_WHITE, 1, 700.0f, 0);
        if (clock / 30 % 2) md_box(at, 161.0f, 3.0f, 34.0f, MD_HEAD, 1);
      } else snprintf(t, sizeof t, "%.*s|%s", md.text.at, md.text.buf, md.text.buf + md.text.at), md_words(t, 184.0f, 159.0f, 656.0f, 1.65f, MD_WHITE, 3, 1);
      snprintf(t, sizeof t, "%d LEFT", S3_LETTERS(md.text.size) - s3_letters(md.text.buf));
      md_text(t, 851.0f, 125.0f, MD_BODY, MD_NOTE, 1, 200.0f, 2);
    } else if (files) {
      char t[1300];
      const char *dir = md_files_dir(), *to = strstr(dir, "/../"), *from = dir; /* (<game>/data/../mods/files: as <game>/mods/files) */
      if (to) while (to > dir && to[-1] != '/') --to;
      snprintf(t, sizeof t, "%.*s%s", to ? (int)(to - dir) : 0, dir, to ? strstr(dir, "/../") + 4 : from);
      md_text(md.want_for == MB_ADD ? "ADD SONGS" : "CHOOSE A FILE", 172.0f, 122.0f, 3.0f, MD_HEAD, 1, 660.0f, 0);
      md_text(t, 172.0f, 152.0f, 1.9f, MD_NOTE, 1, 679.0f, 0);
      if (!md.files.n) md_words(md.want_for == MB_ADD ? "No songs here yet. Copy your .ogg files to this folder, then come back." : md.want_for == MB_IMPORT ? "No mods here yet. Copy your .f3mod files to this folder, then come back." : "No pictures here yet. Copy your .png or .jpg files to this folder, then come back.", 172.0f, 210.0f, 679.0f, MD_BODY, MD_WHITE, 3, 1);
      if (md.files.n > MD_FILE_ROWS) md_scroll_bar(843.0f, 176.0f, 65.0f * MD_FILE_ROWS - 5.0f, md.files.top, MD_FILE_ROWS, md.files.n);
    } else if (card) {
      md_text("NAME AND MAKER", 200.0f, 224.0f, 3.0f, MD_HEAD, 1, 600.0f, 0);
    } else {
      char name[300], ask[340];
      if (sure == MB_RESET_ALL) snprintf(ask, sizeof ask, "PUT ALL PARTS BACK?");
      else md_entry(md_list(), md.row[md_list()], name, sizeof name), snprintf(ask, sizeof ask, "%s %s?", md_sure_word(), md.tab == MD_PLATES && md.info.name[0] ? md.info.name : name);
      md_text(ask, 250.0f, 326.0f, 3.0f, MD_WHITE, 1, 524.0f, 0);
      md_words(sure == MB_RESET_ALL ? "Every part goes back to where the arcade has it, at its own size." : sure == MB_REMOVE ? "The song goes from this pack. The file it came from stays." : "It is gone for good. Export it first if you want to keep a copy.", 250.0f, 366.0f, 524.0f, MD_BODY, MD_NOTE, 2, 1);
    }
    md_draw_buttons(m);
    md_dark = 0;
  }
  const int touch = hud_style() == HUD_STYLE_TOUCH;
  if (touch) { /* the other menus' key, where this screen has it */
    const float *k = MD_BACK;
    hud_ui_button(x0 + k[0], k[1], k[2], k[3], m->key_held == HUD_MENU_BACK), md_text("BACK", x0 + k[0] + 0.5f * k[2], k[1] + 0.5f * k[3], 2.6f, MD_WHITE, 1, k[2], 1);
  }
  if (md.msg_t) { /* over the bottom bar, where it covers nothing to press */
    const float most = 900.0f - (touch ? 110.0f : 0.0f), tw = hud_ui_text_width(md.msg, 2.2f), w = fminf(tw, most) + 44.0f;
    const float x = fmaxf(512.0f - 0.5f * w, touch ? x0 + MD_BACK[0] + MD_BACK[2] + 8.0f : 0.0f);
    md_box(x, 678.0f, w, 62.0f, md.msg_bad ? 0x4D1A21 : 0x141414, 1), md_box(x, 737.0f, w, 3.0f, md.msg_bad ? 0xE03030 : MD_ORANGE, 1);
    if (tw * 0.78f <= most) md_text(md.msg, x + 22.0f, 708.0f, 2.2f, MD_WHITE, 1, w - 43.0f, 0);
    else md_words(md.msg, x + 22.0f, 697.0f, w - 40.0f, 1.9f, MD_WHITE, 2, 1);
  }
  hud_ui_end();
}
