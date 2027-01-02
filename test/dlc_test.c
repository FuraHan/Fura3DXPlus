/* dlc_test.c: what a damaged download may not do (src/dlc.c, src/collide.c; the models: wpk_test.c).
 * cc -g -O1 -fsanitize=address,undefined -Isrc test/dlc_test.c src/dlc.c src/collide.c -lz -lm -o /tmp/dlc_test
 * /tmp/dlc_test <an empty folder> [<a .wcl> <its number of damaged copies>] */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#include "collide.h"
#include "dlc.h"

int car_area_city(int area) { return area; } /* (car.c's) */

static char ROOT[600];
static const char *at(const char *rel) {
  static char b[4][1200];
  static int k;
  k = (k + 1) & 3;
  snprintf(b[k], sizeof b[k], "%s/%s", ROOT, rel);
  return b[k];
}
static void put(const char *rel, const char *text) {
  char p[1200];
  snprintf(p, sizeof p, "%s", at(rel));
  for (char *s = p + strlen(ROOT) + 1; (s = strchr(s, '/')) != NULL; ++s) *s = 0, mkdir(p, 0755), *s = '/';
  FILE *f = fopen(p, "wb");
  assert(f);
  fputs(text, f);
  fclose(f);
}
static int there(const char *rel) { return access(at(rel), F_OK) == 0; }
static int has(const char *rel, const char *text) {
  char b[256] = { 0 };
  FILE *f = fopen(at(rel), "rb");
  if (!f) return 0;
  b[fread(b, 1, sizeof b - 1, f)] = 0;
  fclose(f);
  return !strcmp(b, text);
}

/* a ZIP of n files; method 8 packed, 0 stored. `hurt`: one bit of the last file's bytes turned */
static void w16(FILE *f, unsigned v) { fputc((int)(v & 255), f), fputc((int)(v >> 8 & 255), f); }
static void w32(FILE *f, unsigned long v) { w16(f, (unsigned)(v & 65535)), w16(f, (unsigned)(v >> 16 & 65535)); }
static void zip(const char *rel, const char *const (*file)[2], int n, int method, int hurt) {
  FILE *f = fopen(at(rel), "wb");
  unsigned long off[8], crc[8], cs[8], us[8];
  for (int i = 0; i < n; ++i) {
    static unsigned char out[200000];
    us[i] = strlen(file[i][1]), crc[i] = crc32(0, (const Bytef *)file[i][1], (uInt)us[i]), off[i] = (unsigned long)ftell(f);
    if (method == 8) {
      z_stream z;
      memset(&z, 0, sizeof z);
      assert(deflateInit2(&z, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK);
      z.next_in = (Bytef *)(uintptr_t)file[i][1], z.avail_in = (uInt)us[i], z.next_out = out, z.avail_out = sizeof out;
      assert(deflate(&z, Z_FINISH) == Z_STREAM_END);
      cs[i] = z.total_out;
      deflateEnd(&z);
    } else memcpy(out, file[i][1], cs[i] = us[i]);
    if (hurt && i == n - 1) out[cs[i] / 2] ^= 4;
    w32(f, 0x04034b50), w16(f, 20), w16(f, 0), w16(f, (unsigned)method), w32(f, 0), w32(f, crc[i]), w32(f, cs[i]), w32(f, us[i]), w16(f, (unsigned)strlen(file[i][0])), w16(f, 0);
    fputs(file[i][0], f), fwrite(out, 1, cs[i], f);
  }
  const unsigned long cd = (unsigned long)ftell(f);
  for (int i = 0; i < n; ++i) {
    w32(f, 0x02014b50), w16(f, 20), w16(f, 20), w16(f, 0), w16(f, (unsigned)method), w32(f, 0), w32(f, crc[i]), w32(f, cs[i]), w32(f, us[i]), w16(f, (unsigned)strlen(file[i][0]));
    w16(f, 0), w16(f, 0), w16(f, 0), w16(f, 0), w32(f, 0), w32(f, off[i]);
    fputs(file[i][0], f);
  }
  const unsigned long end = (unsigned long)ftell(f);
  w32(f, 0x06054b50), w16(f, 0), w16(f, 0), w16(f, (unsigned)n), w16(f, (unsigned)n), w32(f, end - cd), w32(f, cd), w16(f, 0);
  fclose(f);
}

static void test_zip(void) {
  static char big[100001];
  for (int i = 0; i < 100000; ++i) big[i] = (char)('a' + (i * 7919 >> 5) % 26);
  const char *const ok[3][2] = { { "manifest.json", "{\"id\":\"pack\"}" }, { "data/", "" }, { "data\\x.wav", big } };
  const char *const v2[2][2] = { { "top/manifest.json", "{\"id\":\"pack\",\"version\":\"2\"}" }, { "top/new.txt", "new" } };
  const char *const evil[2][2] = { { "manifest.json", "{\"id\":\"evil\"}" }, { "../../evil.txt", "x" } };
  const char *const none[1][2] = { { "readme.txt", "x" } };
  for (int method = 0; method <= 8; method += 8) {
    zip("dlc/a.F3DLC", ok, 3, method, 0);
    dlc_scan();
    assert(there("dlc/pack/data/x.wav") && !there("dlc/a.F3DLC"));
    zip("dlc/b.F3DLC", v2, 2, method, 1); /* damaged: the archive and the old version stay */
    dlc_scan();
    assert(there("dlc/b.F3DLC") && there("dlc/pack/data/x.wav") && !there("dlc/pack/new.txt") && !there("dlc/top") && !there("dlc/.unpacking"));
    zip("dlc/b.F3DLC", v2, 2, method, 0); /* whole: it takes the old one's place, whatever its folder's name */
    dlc_scan();
    assert(!there("dlc/b.F3DLC") && has("dlc/pack/new.txt", "new") && !there("dlc/pack/data/x.wav") && !there("dlc/.replaced"));
    zip("e.zip", evil, 2, method, 0);
    assert(dlc_import_file(at("e.zip")) != 0 && !there("evil.txt") && !there("dlc/e") && there("e.zip"));
    zip("n.zip", none, 1, method, 0);
    assert(dlc_import_file(at("n.zip")) != 0);
    put("t.zip", "not a zip at all, but long enough to look for its end");
    assert(dlc_import_file(at("t.zip")) != 0);
  }
  /* cut short anywhere, or with a byte changed anywhere: no crash, and never half a pack */
  zip("c.zip", ok, 3, 8, 0);
  static unsigned char z[300000];
  FILE *f = fopen(at("c.zip"), "rb");
  const size_t n = fread(z, 1, sizeof z, f);
  fclose(f);
  for (int k = 0; k < 300; ++k) {
    const size_t p = k < 150 ? n - 1 - (size_t)k : (size_t)rand() % n;
    const unsigned char was = z[p];
    if (k >= 150) z[p] = (unsigned char)rand();
    f = fopen(at("c.zip"), "wb"), fwrite(z, 1, k < 150 ? p : n, f), fclose(f);
    z[p] = was;
    const char *r = dlc_import_file(at("c.zip"));
    assert(!there("dlc/.unpacking") && (r || there("dlc/pack/data/x.wav") || there("dlc/c")));
  }
}

/* a file over 2 GB as Python's zipfile writes it (the real sizes in a zip64 field): refused as too big, not as damaged, and nothing is unpacked */
static int unpacked;
static int on_big(void) { return unpacked |= there("dlc/.unpacking/big"), 0; }
static void test_too_big(void) {
  const char *const file[2][2] = { { "big/manifest.json", "{\"id\":\"big\"}" }, { "big/map.wpk", "x" } };
  static const struct { long from_end; const char *why; } spot[4] = { /* (the last directory entry: 46 and its name, before the 22 at the end) */
    { 22 + 46 + 11 - 20, "TOO BIG: A FILE IN IT IS OVER 2 GB" }, /* packed */
    { 22 + 46 + 11 - 24, "TOO BIG: A FILE IN IT IS OVER 2 GB" }, /* unpacked */
    { 22 + 46 + 11 - 42, "TOO BIG: OVER 2 GB" },                 /* its place in the archive */
    { 22 - 16, "TOO BIG: OVER 2 GB" } };                         /* the directory's place */
  dlc_on_work(on_big);
  for (int i = 0; i < 4; ++i) {
    zip("big.zip", file, 2, 0, 0);
    FILE *f = fopen(at("big.zip"), "r+b");
    assert(f && fseek(f, -spot[i].from_end, SEEK_END) == 0);
    w32(f, 0xFFFFFFFFul), fclose(f);
    const char *why = dlc_import_file(at("big.zip"));
    assert(why && !strcmp(why, spot[i].why) && !unpacked && !there("dlc/big") && !there("dlc/.unpacking") && there("big.zip"));
  }
  dlc_on_work(NULL);
  zip("big.zip", file, 2, 0, 0);
  assert(!dlc_import_file(at("big.zip")) && there("dlc/big/map.wpk"));
}

/* the list the install page shows: names out of the manifests before anything is unpacked, progress that only goes up, the one that failed */
static float seen;
static int told;
static int on_work(void) {
  const float all = dlc_work_done(1), one = dlc_work_done(0);
  assert(one >= 0 && one <= 1 && all >= seen - 1e-4f && all <= 1);
  if (!told) assert(dlc_work()->n == 3 && !strcmp(dlc_work()->job[2].name, "Third Pack") && dlc_work()->job[2].state == DLC_JOB_WAIT);
  seen = all, told++;
  return 1;
}
static void test_work(void) {
  static char big[150001];
  for (int i = 0; i < 150000; ++i) big[i] = (char)('a' + rand() % 26);
  const char *const one[2][2] = { { "x/manifest.json", "{\"id\":\"one\",\"name\":\"First Pack\",\"type\":\"car\"}" }, { "x/big", big } };
  const char *const three[2][2] = { { "manifest.json", "{\"id\":\"three\",\"name\":\"Third Pack\",\"type\":\"map\"}" }, { "big", big } };
  dlc_work_begin();
  zip("dlc/c.F3DLC", three, 2, 8, 0), zip("dlc/a.F3DLC", one, 2, 0, 0), put("dlc/b.F3DLC", "no archive at all, only some words in a file");
  dlc_on_work(on_work);
  dlc_scan();
  dlc_on_work(NULL);
  const dlc_jobs *w = dlc_work();
  assert(told > 5 && w->shown && w->n == 3 && w->at == 3 && w->bad == 1 && dlc_work_done(1) == 1);
  assert(!strcmp(w->job[0].name, "First Pack") && !strcmp(w->job[0].type, "CARS") && w->job[0].state == DLC_JOB_OK);
  assert(!strcmp(w->job[1].name, "b") && !w->job[1].type[0] && w->job[1].state == DLC_JOB_BAD && w->job[1].why);
  assert(!strcmp(w->job[2].type, "MAP") && w->job[2].state == DLC_JOB_OK && there("dlc/three/big") && there("dlc/one/big"));
  unlink(at("dlc/b.F3DLC"));
  dlc_work_begin();
  dlc_work_add("", 2);
  assert(dlc_work()->n == 3 && dlc_work()->known == 1 && dlc_import_file("") != NULL && dlc_work()->bad == 1 && dlc_work()->at == 1);
  assert(dlc_work_done(1) > 0.3f && dlc_work_done(1) < 0.4f);
}

/* no fixed number of packs, of their lines in dlc_state.cfg, nor of archives in one go (issue #32) */
static void test_many(void) {
  enum { PACKS = 300, ZIPS = 200 };
  char p[64], mf[96];
  const int before = dlc_count();
  for (int i = 0; i < PACKS; ++i) {
    snprintf(p, sizeof p, "dlc/many%03d/manifest.json", i), snprintf(mf, sizeof mf, "{\"id\":\"many%03d\",\"type\":\"map\"}", i);
    put(p, mf);
  }
  for (int i = 0; i < ZIPS; ++i) {
    snprintf(p, sizeof p, "dlc/z%03d.F3DLC", i), snprintf(mf, sizeof mf, "{\"id\":\"zip%03d\",\"type\":\"map\"}", i);
    const char *const one[1][2] = { { "manifest.json", mf } };
    zip(p, one, 1, 0, 0);
  }
  dlc_work_begin();
  assert(dlc_scan() == before + PACKS + ZIPS && dlc_work()->n == ZIPS && dlc_work()->bad == 0 && dlc_work()->job[ZIPS - 1].state == DLC_JOB_OK);
  for (int i = 0; i < dlc_count(); ++i)
    if (strcmp(dlc_get(i)->id, "many299") == 0 || strcmp(dlc_get(i)->id, "zip199") == 0) assert(dlc_set_enabled(i, 0) == 0);
  assert(dlc_scan() == before + PACKS + ZIPS && !dlc_is_enabled("many299") && !dlc_is_enabled("zip199") && dlc_is_enabled("many298"));
  dlc_work_begin();
  for (int i = 149; i >= 0; --i) { /* (a phone's: each one tells how many are still to come) */
    dlc_work_add("nothing.F3DLC", i);
    assert(dlc_work()->n == 150 && dlc_work()->known == 150 - i && (!i || !dlc_work()->job[149].name[0]));
  }
  dlc_work_begin();
}

/* copies of a real collision file with bytes changed: refused, or safe to drive on */
static void test_wcl(const char *path, int copies) {
  FILE *f = fopen(path, "rb");
  assert(f && fseek(f, 0, SEEK_END) == 0);
  const size_t n = (size_t)ftell(f);
  unsigned char *b = malloc(n), *c = malloc(n);
  rewind(f);
  assert(b && c && fread(b, 1, n, f) == n);
  fclose(f);
  col_world w;
  assert(col_load(&w, path) == 0);
  col_free(&w);
  int kept = 0;
  for (int k = 0; k < copies; ++k) {
    memcpy(c, b, n);
    for (int j = 0; j < 1 + k % 8; ++j) c[k % 3 ? (size_t)rand() % n : (size_t)rand() % 40] = (unsigned char)rand();
    f = fopen(at("t.wcl"), "wb"), fwrite(c, 1, k % 7 ? n : (size_t)rand() % n, f), fclose(f);
    if (col_load(&w, at("t.wcl")) != 0) continue;
    kept++;
    for (int q = 0; q < 400; ++q) {
      float y, nn[3];
      int s;
      col_ground_ex(&w, w.x0 + w.cell * (float)w.gw * (float)(rand() % 1000) / 1000.0f, w.z0 + w.cell * (float)w.gh * (float)(rand() % 1000) / 1000.0f, 1e6f, -1e6f, &y, nn, &s);
    }
    col_free(&w);
  }
  printf("wcl: %d damaged copies, %d refused\n", copies, copies - kept);
  free(b), free(c);
}

int main(int argc, char **argv) {
  assert(argc > 1);
  snprintf(ROOT, sizeof ROOT, "%s", argv[1]);
  mkdir(at("save"), 0755), mkdir(at("dlc"), 0755);
  if (!freopen(at("log.txt"), "w", stderr)) return 1; /* (a failed assert is its last line) */
  dlc_init(at("dlc"), at("save"));
  test_zip();
  test_too_big();
  test_work();
  test_many();
  /* a pack with a link in it: the link goes, not what it points to */
  put("own/mine.txt", "mine"), put("dlc/linked/manifest.json", "{\"id\":\"linked\"}");
  assert(symlink(at("own"), at("dlc/linked/there")) == 0);
  dlc_scan();
  for (int i = 0; i < dlc_count(); ++i)
    if (!strcmp(dlc_get(i)->id, "linked")) assert(dlc_uninstall(i) == 0);
  assert(!there("dlc/linked") && has("own/mine.txt", "mine"));
  if (argc > 3) test_wcl(argv[2], atoi(argv[3]));
  puts("dlc_test: all passed");
  return 0;
}
