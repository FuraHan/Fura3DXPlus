/* Desktop check of the player's mods without a window: .f3mod files (src/s3mod.c), music packs (src/music.c) and the liveries' lock (src/livery.c).
 * Each type goes out and comes back the same; damaged, cut-off and changed files are refused whole; no name gets out of its folder.
 * cc -g -fsanitize=address,undefined -DWMMT_EGL -Isrc -Iplatform/sdl2 -Ithird_party/khronos test/s3mod_test.c src/s3mod.c src/music.c src/livery.c
 *   src/cardkey.c -lz -lm -lGLESv2 -o s3mod_test   (GL is only linked, never called; the songs' conversion is test/song_test.c's)
 * ./s3mod_test <an empty folder> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../src/gl.h"
#include "../src/hud.h"
#include "../src/livery.h"
#include "../src/music.h"
#include "../src/render.h"
#include "../src/s3mod.h"
#include "../src/toogg.h"

/* what draws, left out: a picture is anything that starts as a PNG and ends as one */
void hud_picture_shrink(unsigned char *px, int *w, int *h, int by) {}
unsigned char *hud_picture(const void *b, size_t n, int *w, int *h) {
  if (n < 45 || memcmp(b, "\x89PNG", 4) || memcmp((const char *)b + n - 8, "IEND", 4)) return NULL;
  return *w = *h = 8, calloc(64, 4);
}
unsigned hud_picture_tex(const unsigned char *px, int w, int h) { return (void)px, (void)w, (void)h, 1; }
void hud_page_tris(uint32_t t, const float *v, int n, const float m[4], int o) { (void)t, (void)v, (void)n, (void)m, (void)o; }
void hud_ui_tris(uint32_t t, const float *v, int n, const float m[4], const float c[4]) { (void)t, (void)v, (void)n, (void)m, (void)c; }
const unsigned char *hud_ui_glyph(char c) { static const unsigned char G[7]; return (void)c, G; }
void hud_ui_begin(float w, float h) { (void)w, (void)h; }
void hud_ui_end(void) {}
int wpk_page_mesh(const char *p, float **o, int *w, int *a) { return (void)p, (void)w, (void)a, *o = NULL, 0; }
uint8_t *wpk_page_mask(const char *p, int *w, int *h) { return (void)p, (void)w, (void)h, NULL; }
void render_tex_filter(void) {}
/* a song the player takes is any .ogg file, and the conversion a copy; NO_TOOL: there is nothing here to do it with */
static int NO_TOOL;
float bgm_seconds(const char *path) { return s3_exists(path) && s3_ends(path, ".ogg") ? 60.0f : -1; }
static char PLAYING[1300];
void bgm_current(char *out, int n) { snprintf(out, (size_t)n, "%s", PLAYING); }
static struct { int used, made, left; } J[3]; /* (three at once, and the one started last is through first) */
int toogg_start(const char *from, const char *to) {
  size_t n;
  int at = 0;
  while (at < 3 && J[at].used) ++at;
  if (at == 3) return -1;
  uint8_t *b = NO_TOOL ? NULL : s3_read(from, &n, 1u << 20);
  J[at].used = 1, J[at].left = 9 - 3 * at, J[at].made = NO_TOOL ? TOOGG_NONE : b && n > 4 && s3_write(to, b, n) == 0 ? TOOGG_DONE : TOOGG_BAD;
  return free(b), at;
}
int toogg_state(int job) { return J[job].left > 0 ? --J[job].left, TOOGG_BUSY : J[job].made; }
float toogg_part(int job) { return J[job].left > 0 ? 0.5f : 1; }
void toogg_free(int job) { J[job].used = 0; }

static int bad, done;
#define CHECK(x) check((x) != 0, __LINE__, #x)
static void check(int ok, int line, const char *what) {
  ++done;
  if (!ok) ++bad, printf("line %d: %s\n", line, what);
}
static char ROOT[600];
static const char *in(const char *name) {
  static char p[4][900];
  static int k;
  snprintf(p[k = (k + 1) % 4], sizeof p[0], "%s/%s", ROOT, name);
  return p[k];
}
static void put(const char *name, const void *b, size_t n) { CHECK(s3_write(in(name), b, n) == 0); }
static int same(const char *a, const char *b) {
  size_t n = 0, k = 1;
  uint8_t *x = s3_read(a, &n, 1u << 26), *y = s3_read(b, &k, 1u << 26);
  const int r = x && y && n == k && !memcmp(x, y, n);
  free(x), free(y);
  return r;
}
/* refused, and nothing of it left */
static void refused(const char *what, const uint8_t *b, size_t n) {
  char why[96] = "";
  put("bad.s3mod", b, n);
  const int r = s3_unpack(in("bad.s3mod"), in("bad"), why, sizeof why);
  if (r == 0 || s3_exists(in("bad")) || !why[0]) printf("not refused: %s\n", what), ++bad;
  ++done;
  if (r == 0) s3_remove(in("bad"));
}
/* every place of name a (its length) in b as c */
static size_t rename_in(uint8_t *b, size_t n, const char *a, const char *c) {
  size_t k = strlen(a), hits = 0;
  for (size_t i = 0; i + k <= n; ++i)
    if (!memcmp(b + i, a, k)) memcpy(b + i, c, k), ++hits;
  return hits;
}

int main(int argc, char **argv) {
  if (argc < 2) return puts("s3mod_test <an empty folder>"), 2;
  snprintf(ROOT, sizeof ROOT, "%s", argv[1]);
  s3_mkdirs(in("game/mods")), s3_mkdirs(in("game/data"));
  s3_init(in("game/data"), in("game/")); /* (as SDL gives the game folder: with its slash) */
  CHECK(!strcmp(s3_dir(), in("game/mods")));

  /* a file and back */
  uint8_t px[8 * 8 * 4], big[70000];
  for (size_t i = 0; i < sizeof px; ++i) px[i] = (uint8_t)(i * 7);
  for (size_t i = 0; i < sizeof big; ++i) big[i] = (uint8_t)(i * i >> 5);
  size_t pn = 0, zn = 0;
  uint8_t *png = s3_png(px, 8, 8, 1, &pn);
  static const char MAN[] = "{\n  \"s3mod\": 1, \"type\": \"nameplate\", \"name\": \"A \\\"plate\\\" \\\\ here\", \"maker\": \"Me\", \"picture\": \"plate1.png\",\n  \"list\": [\"one\", \"two, [3]\"], \"n\": -2.5 }\n";
  put("m.json", MAN, sizeof MAN - 1), put("p.png", png, pn), put("b.bin", big, sizeof big);
  char why[96] = "", a[900], b[900], c[900];
  snprintf(a, sizeof a, "%s", in("m.json")), snprintf(b, sizeof b, "%s", in("p.png")), snprintf(c, sizeof c, "%s", in("b.bin"));
  const char *paths[3] = { a, b, c }, *names[3] = { "manifest.json", "plate1.png", "data12.bin" };
  CHECK(s3_pack(in("t.f3mod"), paths, names, 3, why, sizeof why) == 0);
  CHECK(s3_unpack(in("t.f3mod"), in("out"), why, sizeof why) == 0);
  CHECK(s3_is_mod("a.f3mod") && s3_is_mod("B.S3MOD") && !s3_is_mod("a.zip") && !s3_is_mod(".f3mod")); /* (Super3DX+'s are taken in too) */
  CHECK(same(a, in("out/manifest.json")) && same(b, in("out/plate1.png")) && same(c, in("out/data12.bin")));
  CHECK(s3_unpack(in("t.f3mod"), in("out"), why, sizeof why) != 0); /* (never over what is there) */
  CHECK(same(c, in("out/data12.bin")));
  char *json = s3_peek(in("t.f3mod"), why, sizeof why), text[64];
  CHECK(json != NULL);
  s3_info i;
  s3_info_read(json, &i);
  CHECK(i.type == S3_PLATE && !strcmp(i.name, "A \"plate\" \\ here") && !strcmp(i.maker, "Me"));
  float num = 0;
  CHECK(s3_json_num(json, "n", &num) && num == -2.5f && s3_json_item(json, "list", 1, text, sizeof text) && !strcmp(text, "two, [3]") && !s3_json_item(json, "list", 2, text, sizeof text));
  free(json);
  /* names in any alphabet: as they are, as \u codes, broken, with a line's direction turned; cut between letters */
  static const char NAMES[] = "{\"type\":\"music\",\"name\":\"\xE6\xB9\xBE\xE5\xB2\xB8 _A\",\"maker\":\"\\u6e7e\\u5CB8\\u00e9 \\ud83d\\ude97\",\"description\":\"a\xFF\xE6\xB9z\xE2\x80\xAE\\u202Eb\\nc\\ud83d\"}";
  s3_info_read(NAMES, &i);
  CHECK(!strcmp(i.name, "\xE6\xB9\xBE\xE5\xB2\xB8 _A") && !strcmp(i.maker, "\xE6\xB9\xBE\xE5\xB2\xB8\xC3\xA9 \xF0\x9F\x9A\x97") && !strcmp(i.note, "azb c"));
  char wide[400] = "", latin[400];
  for (int k = 0; k < 90; ++k) strcat(wide, "\xE6\xB9\xBE");
  memset(latin, 'x', 200), latin[200] = 0;
  CHECK(s3_letters(wide) == 90 && s3_letters(s3_clean(wide, sizeof i.name)) == 32 && strlen(wide) == 96 && strlen(s3_clean(latin, sizeof i.name)) == 32);
  for (size_t size = 1; size < 12; ++size) { /* (no room is written past, no letter is cut) */
    char small[16];
    memset(small, 'Z', sizeof small);
    CHECK(s3_json_str("{\"k\":\"\xE6\xB9\xBE\\ud83d\\ude97x\"}", "k", small, size) && strlen(small) < size && small[size] == 'Z' && !strcmp(small, size > 8 ? "\xE6\xB9\xBE\xF0\x9F\x9A\x97x" : size > 7 ? "\xE6\xB9\xBE\xF0\x9F\x9A\x97" : size > 3 ? "\xE6\xB9\xBE" : ""));
  }
  s3_title("/x/\xE6\xB9\xBE\xE5\xB2\xB8_1.5.m4a", text, sizeof text);
  CHECK(!strcmp(text, "\xE6\xB9\xBE\xE5\xB2\xB8_1.5"));

  /* damaged */
  uint8_t *z = s3_read(in("t.f3mod"), &zn, 1u << 26), *w = malloc(zn);
  for (size_t n = 0; n < zn; n += n < 400 || n + 400 > zn ? 1 : 97) refused("cut off", z, n);
  int let = 0;
  for (size_t n = 0; n < zn; n += n < 400 || n + 400 > zn ? 1 : 97) { /* (a bit of a header that says nothing, a date's, may go by: then what comes out is still right) */
    memcpy(w, z, zn), w[n] ^= 1 << n % 8;
    put("bad.s3mod", w, zn);
    if (s3_unpack(in("bad.s3mod"), in("bad"), why, sizeof why) == 0) {
      ++let;
      CHECK(!s3_exists(in("bad/manifest.json")) || same(a, in("bad/manifest.json")));
      CHECK(!s3_exists(in("bad/data12.bin")) || same(c, in("bad/data12.bin")));
      s3_remove(in("bad"));
    } else CHECK(!s3_exists(in("bad")));
  }
  static const char *const OUTSIDE[] = { "../../ab12", "/tmp/ab123", "..\\..\\a12", "C:\\ab12345", "a/b/ab1234", ".hidden123", "con:123456" };
  for (size_t k = 0; k < sizeof OUTSIDE / sizeof OUTSIDE[0]; ++k) {
    memcpy(w, z, zn);
    CHECK(rename_in(w, zn, "data12.bin", OUTSIDE[k]) == 2);
    refused(OUTSIDE[k], w, zn);
  }
  memcpy(w, z, zn);
  CHECK(rename_in(w, zn, "manifest.json", "manifest.jsox") == 2);
  CHECK(s3_peek((put("bad.s3mod", w, zn), in("bad.s3mod")), why, sizeof why) == NULL);

  /* a music pack: made, saved, out, in and the same */
  const int m = music_new("My pack");
  CHECK(m >= 0);
  if (m >= 0) {
    char dir[900], id[56];
    snprintf(dir, sizeof dir, "%s", music_dir(m)), snprintf(id, sizeof id, "%s", music_at(m)->id);
    static const char PACK[] = "{ \"s3mod\": 1, \"type\": \"music\", \"name\": \"My pack\", \"songs\": [\"a.ogg\", \"../x.ogg\", \"missing.ogg\"], \"titles\": [\"First\", \"No\", \"Gone\"] }";
    snprintf(b, sizeof b, "%.800s/manifest.json", dir), CHECK(s3_write(b, PACK, sizeof PACK - 1) == 0);
    snprintf(b, sizeof b, "%.800s/a.ogg", dir), CHECK(s3_write(b, big, 5000) == 0);
    music_scan();
    int k = music_find(id);
    CHECK(k >= 0 && music_at(k)->n == 1 && !strcmp(music_at(k)->song[0].title, "First")); /* (a name that leaves the folder, a song that is not there: passed over) */
    /* a song's loudness: kept in the pack, not in what is exported; what a file says of it has its bounds */
    music_at(k)->song[0].loud = -6, CHECK(music_save(k) == 0), music_scan(), k = music_find(id);
    CHECK(k >= 0 && music_at(k)->song[0].loud == -6 && music_gain() == 1.0f);
    snprintf(PLAYING, sizeof PLAYING, "%s", music_at(k)->path[0]);
    CHECK(fabsf(music_gain() - 0.501f) < 0.001f);
    CHECK(k >= 0 && music_export(k, in("mu.s3mod"), why, sizeof why) == 0 && music_at(k)->song[0].loud == -6);
    CHECK(s3_unpack(in("mu.s3mod"), in("mu"), why, sizeof why) == 0 && same(b, in("mu/a.ogg")));
    char *man = (char *)s3_read(in("mu/manifest.json"), NULL, 1u << 20);
    CHECK(man && strstr(man, "seconds") && !strstr(man, "loudness"));
    free(man);
    static const char LOUD[] = "{ \"s3mod\": 1, \"type\": \"music\", \"name\": \"My pack\", \"songs\": [\"a.ogg\"], \"titles\": [\"First\"], \"loudness\": [\"99\"] }";
    char m2[1000];
    snprintf(m2, sizeof m2, "%.800s/manifest.json", dir), CHECK(s3_write(m2, LOUD, sizeof LOUD - 1) == 0);
    music_scan(), k = music_find(id);
    CHECK(k >= 0 && music_at(k)->song[0].loud == MUSIC_LOUD), music_at(k)->song[0].loud = 0;
    /* songs added: an .ogg at once, the others one after the other, a damaged one passed over; and what was brought in is gone */
    const char *next = NULL;
    float part = -1;
    int turns = 0, ok = 0, no = 0;
    put("one.wav", big, 3000), put("two.ogg", big, 5000), put("bad.mp3", "ID3", 3), put("note.txt", "no", 2);
    CHECK(music_add(k, in("two.ogg"), why, sizeof why) == 0 && music_at(k)->n == 2 && !strcmp(music_at(k)->song[1].file, "two.ogg") && music_at(k)->song[1].secs == 60);
    CHECK(music_add(k, in("one.wav"), why, sizeof why) == 1 && music_add(k, in("bad.mp3"), why, sizeof why) == 1 && music_add(k, in("one.wav"), why, sizeof why) == 1);
    CHECK(music_add(k, in("note.txt"), why, sizeof why) == -1 && music_add(k, in("gone.mp3"), why, sizeof why) == -1);
    CHECK(music_waiting(k, 1, &next, &part) == 3 && !strcmp(next, "bad") && part == 0 && music_export(k, in("early.s3mod"), why, sizeof why) != 0);
    for (int r; turns < 90 && music_waiting(-1, -1, NULL, NULL); ++turns) r = music_convert(why, sizeof why), ok += r > 0, no += r < 0;
    CHECK(ok == 2 && no == 1 && music_at(k)->n == 4 && !strcmp(music_at(k)->song[3].file, "one_2.ogg"));
    for (int s = music_at(k)->n; s < MUSIC_SONGS; ++s) music_add(k, in("one.wav"), why, sizeof why);
    CHECK(music_add(k, in("one.wav"), why, sizeof why) == -1 && music_waiting(k, -1, NULL, NULL) == MUSIC_SONGS - 4); /* (full with those that wait) */
    NO_TOOL = 1;
    while (music_waiting(-1, -1, NULL, NULL)) music_convert(why, sizeof why);
    CHECK(music_at(k)->n == 4 && strstr(why, "ffmpeg"));
    /* in the order they were added; and into no other pack when theirs is deleted meanwhile */
    NO_TOOL = 0;
    static const char *const ORDER[] = { "z1", "z2", "z3", "z4", "z5", "z6", "z7" };
    for (int s = 0; s < 7; ++s) snprintf(b, sizeof b, s % 3 == 1 ? "%s.ogg" : "%s.wav", ORDER[s]), put(b, big, 3000), CHECK(music_add(k, in(b), why, sizeof why) == 1);
    while (music_waiting(-1, -1, NULL, NULL)) music_convert(why, sizeof why);
    CHECK(music_at(k)->n == 11);
    for (int s = 0; s < 7; ++s) CHECK(!strcmp(music_at(k)->song[4 + s].title, ORDER[s]));
    while (music_at(k)->n > 4) music_remove(k, 4);
    int gone = music_new("Gone");
    k = music_find(id);
    for (int s = 0; s < 7; ++s) snprintf(b, sizeof b, s % 3 == 1 ? "%s.ogg" : "%s.wav", ORDER[s]), CHECK(gone >= 0 && music_add(gone, in(b), why, sizeof why) == 1);
    CHECK(music_convert(why, sizeof why) == 0 && music_add(k, in("z1.wav"), why, sizeof why) == 1);
    snprintf(b, sizeof b, "%s", music_at(gone)->id);
    music_delete(gone), gone = music_new("Gone"), k = music_find(id);
    CHECK(gone >= 0 && !strcmp(music_at(gone)->id, b) && !music_waiting(gone, -1, NULL, NULL) && music_waiting(k, -1, NULL, NULL) == 1); /* (one of the same name) */
    while (music_waiting(-1, -1, NULL, NULL)) CHECK(music_convert(why, sizeof why) >= 0);
    CHECK(!music_at(gone)->n && music_at(k)->n == 5);
    music_remove(k, 4), music_delete(gone);
    music_scan();
    CHECK(music_at(music_find(id))->n == 4 && !s3_exists(in("game/mods/incoming/song_1.ogg")) && !s3_exists(in("game/mods/incoming/song_2.wav")));
  }

  /* a livery: its layers written and read, then exported, sealed */
  livery l = { 0 }, q;
  snprintf(l.info.name, sizeof l.info.name, "Red \"one\""), snprintf(l.info.maker, sizeof l.info.maker, "\xE6\xB9\xBE\xE5\xB2\xB8"), snprintf(l.info.note, sizeof l.info.note, "For the test");
  for (int k = 0; k < 110; ++k) strcat(l.info.note, k % 2 ? "\xE3\x81\xAE" : "\xE5\xB2\xB8"); /* (longer than any text was when the names were plain letters) */
  s3_clean(l.info.note, sizeof l.info.note);
  l.fill = 0x1C4141C, l.n = 2;
  l.layer[0] = (liv_layer){ .side = LIV_TOP, .flip = 1, .x = -3.25f, .y = 1.5f, .w = 12.0f, .turn = -45, .alpha = 0.55f, .pic = "pic_1.png" };
  l.layer[1] = (liv_layer){ .side = LIV_FLAT, .w = 1, .alpha = 1, .pic = "pic_2.png" };
  CHECK(liv_free_slot("a_car") == 1 && !liv_read("a_car", 1, &q));
  CHECK(liv_write("a_car", 1, &l) == 0 && liv_free_slot("a_car") == 2);
  CHECK(liv_read("a_car", 1, &q) && q.n == 2 && q.fill == l.fill && !q.locked && !strcmp(q.info.car, "a_car") && !strcmp(q.info.name, l.info.name));
  CHECK(!memcmp(&q.layer[0], &l.layer[0], sizeof l.layer[0]) && !memcmp(&q.layer[1], &l.layer[1], sizeof l.layer[1]));
  CHECK(liv_export("a_car", 1, in("l.s3mod"), why, sizeof why) != 0); /* (no page yet) */
  snprintf(b, sizeof b, "%.800s/page.png", liv_dir("a_car", 1)), CHECK(s3_write(b, png, pn) == 0);
  CHECK(liv_export("a_car", 1, in("l.s3mod"), why, sizeof why) == 0);
  snprintf(c, sizeof c, "%s", liv_dir("a_car", 2));
  CHECK(s3_unpack(in("l.s3mod"), c, why, sizeof why) == 0 && liv_read("a_car", 2, &q) && q.locked && q.n == 0 && liv_check(c, &q) == 0);
  CHECK(!strcmp(q.info.name, l.info.name) && !strcmp(q.info.maker, l.info.maker) && !strcmp(q.info.note, l.info.note) && s3_letters(q.info.note) == s3_letters(l.info.note));
  CHECK(liv_export("a_car", 2, in("again.s3mod"), why, sizeof why) != 0 && !s3_exists(in("again.s3mod"))); /* (one that is sealed stays its maker's) */
  size_t bn = 0, mn = 0;
  snprintf(a, sizeof a, "%.800s/page.bin", c), snprintf(b, sizeof b, "%.800s/manifest.json", c);
  uint8_t *bin = s3_read(a, &bn, 1u << 26), *man = s3_read(b, &mn, 1u << 20);
  CHECK(bin && bn == pn + 16 && memcmp(bin + 16, "\x89PNG", 4)); /* (no picture viewer opens it) */
  static const char *const FIELD[][2] = { { "Red", "Bed" }, { "\xB9\xBE\xE5", "\xB9\xBD\xE5" }, { "For the", "Not the" }, { "a_car", "b_car" }, { "\"locked\": 1", "\"locked\": 0" }, { "\"seal\": \"", "\"seal\": \"0" } };
  for (size_t k = 0; k < sizeof FIELD / sizeof FIELD[0]; ++k) {
    char *t = calloc(mn + 32, 1);
    memcpy(t, man, mn);
    char *at = strstr(t, FIELD[k][0]);
    CHECK(at != NULL);
    if (at) {
      memcpy(at, FIELD[k][1], strlen(FIELD[k][1])); /* (the seal's: its first digit) */
      if (k == 5 && !memcmp(t, man, mn)) at[strlen(FIELD[k][1]) - 1] = '1';
      CHECK(s3_write(b, t, mn) == 0);
      CHECK(!liv_read("a_car", 2, &q) || liv_check(c, &q) != 0);
    }
    free(t);
  }
  CHECK(s3_write(b, man, mn) == 0 && liv_read("a_car", 2, &q) && liv_check(c, &q) == 0);
  for (size_t k = 0; bin && k < bn; k += 1 + bn / 60) {
    bin[k] ^= 4, CHECK(s3_write(a, bin, bn) == 0 && liv_check(c, &q) != 0), bin[k] ^= 4;
  }
  CHECK(s3_write(a, bin, bn - 1) == 0 && liv_check(c, &q) != 0);
  CHECK(s3_write(a, bin, 3) == 0 && liv_check(c, &q) != 0);
  /* as many pictures as there may be, and no more; every place of a car taken */
  livery many = { 0 };
  for (many.n = 0; many.n < LIV_LAYERS; ++many.n) many.layer[many.n] = (liv_layer){ .side = many.n % LIV_FLAT, .x = (float)many.n, .w = 1, .alpha = 1 }, snprintf(many.layer[many.n].pic, 24, "p%d.png", many.n);
  CHECK(liv_write("b_car", 1, &many) == 0 && liv_read("b_car", 1, &q) && q.n == LIV_LAYERS && !memcmp(q.layer, many.layer, sizeof q.layer));
  snprintf(b, sizeof b, "%.800s/manifest.json", liv_dir("b_car", 1));
  size_t ln = 0;
  char *lm = (char *)s3_read(b, &ln, 1u << 20), *more = lm ? malloc(ln + 60) : NULL, *cut = lm ? strstr(lm, "\"layers\": [") + 11 : NULL;
  CHECK(more != NULL);
  if (more) {
    const int k = sprintf(more, "%.*s\"LEFT first.png 0 0 1 0 0 1\",%s", (int)(cut - lm), lm, cut);
    CHECK(s3_write(b, more, (size_t)k) == 0 && liv_read("b_car", 1, &q) && q.n == LIV_LAYERS && !strcmp(q.layer[0].pic, "first.png") && !strcmp(q.layer[LIV_LAYERS - 1].pic, "p298.png"));
  }
  free(lm), free(more), many.n = 1;
  for (int k = 2; k <= LIV_SLOTS; ++k) CHECK(liv_free_slot("b_car") == k && liv_write("b_car", k, &many) == 0);
  CHECK(liv_free_slot("b_car") == 0 && liv_read("b_car", LIV_SLOTS, &q) && !liv_read("b_car", LIV_SLOTS + 1, &q));
  /* layers that say nonsense: passed over, not followed */
  static const char ODD[] = "{ \"type\": \"livery\", \"car\": \"a_car\", \"layers\": [\"LEFT ../../x.png 0 0 1 0 0 1\", \"UNDER pic_1.png 0 0 1 0 0 1\", \"LEFT pic_1.png nan 0 1 0 0 1\", \"LEFT pic_1.png 0 0 -1 0 0 1\", \"LEFT\", \"\", "
                            "\"RIGHT pic_1.png 1 2 3 4 0 1\"] }";
  snprintf(b, sizeof b, "%.800s/manifest.json", c);
  CHECK(s3_write(b, ODD, sizeof ODD - 1) == 0 && liv_read("a_car", 2, &q) && q.n == 1 && q.layer[0].side == LIV_RIGHT);

  free(png), free(z), free(w), free(bin), free(man);
  printf("%d checks, %d failed (%d changed bits said nothing)\n", done, bad, let);
  return bad != 0;
}
