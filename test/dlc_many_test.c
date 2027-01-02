/* dlc_many_test.c: many packs at once (src/dlc.c, src/cardlc.c): all of them listed, the first CARDLC_MAX cars in use, the rest named in the log. Needs no game data.
 * cc -g -O1 -w -fsanitize=address,undefined -DWMMT_EGL -Isrc -Itest/stub -Ithird_party/khronos test/dlc_many_test.c src/dlc.c src/cardlc.c src/render.c \
 *    -lz -lm -Wl,--unresolved-symbols=ignore-all -no-pie -o /tmp/dlc_many_test      (no GL: only the parts that read the files run)
 * /tmp/dlc_many_test <an empty folder> */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zlib.h>

#include "anm.h"
#include "cardlc.h"
#include "dlc.h"

enum { TRACKS = 9, PACK0 = 100 };
int car_area_city(int area) { return area; } /* (car.c's) */

/* anm.c's added pictures: as there, only the pointer into the pack's file is kept */
static struct { int id, w, h; const unsigned char *z; unsigned size; } PIC[4000];
static int n_pic;
int anm_add(int id, int w, int h, const unsigned char *z, unsigned size) {
  assert(n_pic < 4000);
  PIC[n_pic].id = id, PIC[n_pic].w = w, PIC[n_pic].h = h, PIC[n_pic].z = z, PIC[n_pic++].size = size;
  return 1;
}
void anm_drop_added(void) { n_pic = 0; }
int anm_sprite(int id) {
  for (int i = 0; i < n_pic; ++i)
    if (PIC[i].id == id) return i;
  return -1;
}

static char ROOT[500], LOG[600];
static void put(const char *rel, const void *data, size_t n) {
  char p[1200];
  snprintf(p, sizeof p, "%s/%s", ROOT, rel);
  for (char *s = p + strlen(ROOT) + 1; (s = strchr(s, '/')) != NULL; ++s) *s = 0, mkdir(p, 0755), *s = '/';
  FILE *f = fopen(p, "wb");
  assert(f && fwrite(data, 1, n, f) == n);
  fclose(f);
}
static void w16(unsigned char **p, unsigned v) { *(*p)++ = (unsigned char)v, *(*p)++ = (unsigned char)(v >> 8); }
static void w32(unsigned char **p, unsigned v) { w16(p, v & 65535), w16(p, v >> 16); }

/* car i: its plate is a picture of one shade, i */
static void put_car(const char *dir, int i) {
  char rel[200], m[600];
  snprintf(rel, sizeof rel, "%s/car%04d/manifest.json", dir, i);
  snprintf(m, sizeof m, "{\"id\":\"car%04d\",\"name\":\"Car %04d\",\"type\":\"car\",\"car_model\":\"m.wpk\",\"car_pictures\":\"names.bin\",\"car_base\":\"%s\",\"car_maker\":\"MAKER %03d\"}",
           i, i, CARDB_PACKS[CARDB_CARS[0][0].colors[0].pack], i / 5);
  put(rel, m, strlen(m));
  unsigned char model[256] = "WPK1", px[64 * 16 * 4], file[2000] = "WMN3", *p = file + 4; /* (a model with nothing in it) */
  snprintf(rel, sizeof rel, "%s/car%04d/m.wpk", dir, i);
  put(rel, model, sizeof model);
  memset(px, i, sizeof px);
  uLongf z = sizeof file - 20;
  assert(compress(file + 20, &z, px, sizeof px) == Z_OK);
  w32(&p, 1), w32(&p, 2), w16(&p, 64), w16(&p, 16), w32(&p, (unsigned)z);
  snprintf(rel, sizeof rel, "%s/car%04d/names.bin", dir, i);
  put(rel, file, 20 + z);
}
static void put_track(const char *dir, int i) {
  char rel[200], m[600];
  snprintf(rel, sizeof rel, "%s/track%d/manifest.json", dir, i);
  snprintf(m, sizeof m, "{\"id\":\"track%d\",\"type\":\"course\",\"wcl\":\"t.wcl\",\"wpk\":\"t.wpk\",\"track\":{\"laps\":2,\"gates\":[{\"pos\":[0,0,0]},{\"pos\":[9,0,%d]}]}}", i, i);
  put(rel, m, strlen(m));
}

/* the log's lines with `what` in them since the last time */
static long log_at;
static int logged(const char *what) {
  char line[2000];
  int n = 0;
  fflush(stderr);
  FILE *f = fopen(LOG, "r");
  assert(f && fseek(f, log_at, SEEK_SET) == 0);
  while (fgets(line, sizeof line, f)) n += strstr(line, what) != NULL;
  fclose(f);
  return n;
}
static void log_from_here(void) {
  fflush(stderr);
  struct stat st;
  assert(stat(LOG, &st) == 0);
  log_at = (long)st.st_size;
}
static int pack_at(const char *id) {
  for (int i = 0; i < dlc_count(); ++i)
    if (!strcmp(dlc_get(i)->id, id)) return i;
  return -1;
}
static int car_at(const char *name) {
  for (int i = 0; i < CARDLC_COUNT; ++i) {
    char s[33];
    cardlc_row_name(i, s, sizeof s);
    if (!strcmp(s, name)) return i;
  }
  return -1;
}

/* the page: car i of the folder is its number i, with its own picture, and drives as a car of the arcade's own numbers */
static void check_page(int cars) {
  assert(CARDLC_COUNT == cars && n_pic == cars);
  for (int i = 0; i < cars; ++i) {
    const cardb_car *c = &cardlc_cars[CARDB_CUSTOM][i];
    const int at = anm_sprite(c->plate);
    unsigned char px[64 * 16 * 4];
    char name[33], want[33];
    uLongf n = sizeof px;
    cardlc_row_name(i, name, sizeof name), snprintf(want, sizeof want, "Car %04d", i);
    assert(!strcmp(name, want) && at >= 0 && uncompress(px, &n, PIC[at].z, PIC[at].size) == Z_OK && n == sizeof px && px[0] == (i & 255) && px[n - 1] == (i & 255));
    assert(c->colors[0].pack == PACK0 + i && cardlc_find(cardlc_id(i), 0) == i);
    int mk = CARDB_CUSTOM, car = i;
    cardlc_told(&mk, &car);
    assert(mk == 0 && car == 0);
    const int g = cardlc_maker_of(i);
    assert(g == i / 5 && cardlc_maker_first(g) <= i && i < cardlc_maker_first(g + 1));
  }
}

static void many(int cars) {
  char dir[64], rel[100], full[700];
  const int active = cars < CARDLC_MAX ? cars : CARDLC_MAX;
  snprintf(dir, sizeof dir, "dlc%d", cars);
  for (int i = 0; i < cars; ++i) put_car(dir, i);
  for (int i = 0; i < TRACKS; ++i) put_track(dir, i);
  snprintf(rel, sizeof rel, "save%d/x", cars), put(rel, "", 0);
  *strrchr(rel, '/') = 0;
  char save[700];
  snprintf(full, sizeof full, "%s/%s", ROOT, dir), snprintf(save, sizeof save, "%s/%s", ROOT, rel);
  log_from_here();
  dlc_init(full, save);
  cardlc_load(PACK0, NULL);
  assert(dlc_count() == cars + TRACKS && dlc_course_count() == TRACKS);
  check_page(active);
  assert(logged("drives as") == active && logged("left out: too many car packs") == cars - active && logged("left out") == cars - active);
  assert(!cardlc_changed());

  /* what is switched off stays off over a scan, however many packs there are, and the next car takes its place */
  for (int i = 0; i < dlc_count(); ++i) dlc_set_enabled(i, 1);
  assert(dlc_set_enabled(pack_at("car0000"), 0) == 0 && dlc_set_enabled(pack_at("track8"), 0) == 0 && cardlc_changed());
  char last[20], next[33];
  snprintf(last, sizeof last, "car%04d", cars - 1);
  dlc_set_enabled(pack_at(last), 0);
  log_from_here();
  dlc_scan();
  cardlc_load(PACK0, NULL);
  const int on = cars - 2;
  assert(dlc_count() == cars + TRACKS && dlc_course_count() == TRACKS - 1);
  assert(!dlc_is_enabled("car0000") && !dlc_is_enabled(last) && !dlc_is_enabled("track8") && dlc_is_enabled("car0001"));
  assert(CARDLC_COUNT == (on < CARDLC_MAX ? on : CARDLC_MAX) && logged("too many car packs") == on - CARDLC_COUNT);
  snprintf(next, sizeof next, "Car %04d", CARDLC_COUNT);
  assert(car_at("Car 0000") < 0 && car_at(next) == CARDLC_COUNT - 1);

  assert(dlc_uninstall(pack_at("car0001")) == 0 && dlc_count() == cars + TRACKS - 1);
  cardlc_load(PACK0, NULL);
  assert(car_at("Car 0001") < 0 && car_at("Car 0002") == 0);
  if (on > CARDLC_MAX) { /* a card's car stays, the last without one goes */
    dlc_set_enabled(pack_at(last), 1);
    char owned[40], name[33];
    snprintf(owned, sizeof owned, "\n%s\n", last), snprintf(name, sizeof name, "Car %04d", cars - 1);
    cardlc_load(PACK0, owned);
    assert(CARDLC_COUNT == CARDLC_MAX && car_at(name) == CARDLC_MAX - 1 && car_at("Car 0002") == 0);
    cardlc_load(PACK0, NULL);
    assert(car_at(name) < 0);
  }
  printf("%d cars and %d tracks: all listed, %d cars in use\n", cars, TRACKS, active);
}

/* more archives in one go than the list of them had places (128) */
static void many_archives(void) {
  enum { N = 300 };
  log_from_here();
  dlc_work_begin();
  for (int i = 0; i < N; ++i) {
    char rel[100];
    snprintf(rel, sizeof rel, "dlc31/bad%03d.F3DLC", i);
    put(rel, "no archive", 10);
  }
  dlc_scan();
  assert(dlc_work()->n == N && dlc_work()->at == N && dlc_work()->bad == N && logged("was not installed") == N);
  assert(!strcmp(dlc_work()->job[N - 1].name, "bad299") && dlc_work()->job[0].state == DLC_JOB_BAD);
  dlc_work_begin();
  dlc_work_add("", 2 * N); /* (the page shows those to come too) */
  assert(dlc_work()->n == 2 * N + 1 && dlc_work()->known == 1 && !dlc_work()->job[2 * N].name[0] && dlc_work_done(1) == 0);
}

int main(int argc, char **argv) {
  assert(argc > 1);
  snprintf(ROOT, sizeof ROOT, "%s", argv[1]), snprintf(LOG, sizeof LOG, "%s/log.txt", ROOT);
  if (!freopen(LOG, "w", stderr)) return 1; /* (a failed assert is its last line) */
  cardlc_load(PACK0, NULL); /* (no pack yet: the table alone) */
  assert(CARDLC_COUNT == 0);
  many(CARDLC_MAX + 10), many(200), many(127), many(64), many(31);
  many_archives();
  puts("dlc_many_test: all passed");
  return 0;
}
