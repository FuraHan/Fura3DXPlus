/* The music packs in mods/music (music.h) */
#include "music.h"

#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bgm.h"
#include "gl.h"
#include "hud.h"
#include "toogg.h"

#ifdef __SWITCH__
#define MUSIC_NOT_ONE "%.100s: only .ogg songs play on the Switch. A PC or a phone makes them from others"
#define MUSIC_NO_TOOL "This .ogg is not Vorbis: only that plays on the Switch. A PC or a phone converts it"
#else
#define MUSIC_NOT_ONE "%.100s is not a song: .mp3 .m4a .flac .ogg .opus .wav and the like are"
#define MUSIC_NO_TOOL "This PC has no ffmpeg to convert songs with: install it, or add .ogg songs"
#endif

static music_pack *P;
static int N;
static char (*KEYS)[56];
static int NKEYS;

static const char *root(void) {
  static char p[1200];
  snprintf(p, sizeof p, "%s/music", s3_dir());
  return p;
}
const char *music_dir(int i) {
  static char p[1300];
  snprintf(p, sizeof p, "%s/%s", root(), P[i].id);
  return p;
}
int music_packs(void) { return N; }
music_pack *music_at(int i) { return &P[i]; }
int music_find(const char *id) {
  for (int i = 0; i < N; ++i)
    if (!strcmp(P[i].id, id)) return i;
  return -1;
}
int music_key(const char *id) {
  for (int k = 0; k < NKEYS; ++k)
    if (!strcmp(KEYS[k], id)) return k + 1;
  void *p = strlen(id) < sizeof KEYS[0] && NKEYS < 30000 ? realloc(KEYS, sizeof KEYS[0] * (size_t)(NKEYS + 1)) : NULL;
  if (!p) return 0;
  KEYS = p;
  strcpy(KEYS[NKEYS], id);
  return ++NKEYS;
}
const char *music_key_id(int key) { return key > 0 && key <= NKEYS ? KEYS[key - 1] : ""; }
music_pack *music_by_key(int key) {
  const int i = key > 0 && key <= NKEYS ? music_find(KEYS[key - 1]) : -1;
  return i >= 0 && P[i].n > 0 ? &P[i] : NULL;
}

static void paths(int i) {
  char p[1400];
  for (int k = 0; k < MUSIC_SONGS; ++k) free(P[i].path[k]), P[i].path[k] = NULL;
  for (int k = 0; k < P[i].n; ++k) snprintf(p, sizeof p, "%s/%s", music_dir(i), P[i].song[k].file), P[i].path[k] = strdup(p);
}
static int plain(const char *s) { return *s && *s != '.' && !strchr(s, '/') && !strchr(s, '\\') && !strchr(s, ':'); }

static int by_id(const void *a, const void *b) { return strcmp(((const music_pack *)a)->id, ((const music_pack *)b)->id); }
void music_scan(void) {
  for (int i = 0; i < N; ++i) {
    for (int k = 0; k < MUSIC_SONGS; ++k) free(P[i].path[k]);
    free(P[i].song);
    if (P[i].tex) glDeleteTextures(1, &P[i].tex);
  }
  free(P), P = NULL, N = 0;
  static int once;
  if (!once++ && s3_dir()[0]) { /* (songs left there by a game that was closed at it) */
    char in[1200];
    snprintf(in, sizeof in, "%s/incoming", s3_dir());
    s3_remove(in);
  }
  DIR *d = s3_dir()[0] ? opendir(root()) : NULL;
  if (!d) return;
  for (struct dirent *e; (e = readdir(d));) {
    char p[1500];
    if (e->d_name[0] == '.' || strlen(e->d_name) >= sizeof P[0].id) continue;
    snprintf(p, sizeof p, "%s/%s/manifest.json", root(), e->d_name);
    char *json = (char *)s3_read(p, NULL, 1u << 20);
    void *more = json ? realloc(P, sizeof *P * (size_t)(N + 1)) : NULL;
    if (!more) {
      free(json);
      continue;
    }
    P = more;
    music_pack *m = &P[N];
    memset(m, 0, sizeof *m);
    strcpy(m->id, e->d_name);
    s3_info_read(json, &m->info);
    m->song = calloc(MUSIC_SONGS, sizeof *m->song);
    if (m->info.type == S3_MUSIC && m->song) {
      if (!s3_json_str(json, "cover", m->cover, sizeof m->cover) || !plain(m->cover)) m->cover[0] = 0;
      for (int k = 0; k < MUSIC_SONGS; ++k) {
        music_song *s = &m->song[m->n];
        if (!s3_json_item(json, "songs", k, s->file, sizeof s->file)) break;
        if (!s3_json_item(json, "titles", k, s->title, sizeof s->title) || !s->title[0]) snprintf(s->title, sizeof s->title, "%s", s->file);
        s3_clean(s->title, sizeof s->title);
        char secs[12];
        s->secs = s3_json_item(json, "seconds", k, secs, sizeof secs) ? atoi(secs) : 0;
        s->loud = s3_json_item(json, "loudness", k, secs, sizeof secs) ? atoi(secs) : 0;
        s->loud = s->loud > MUSIC_LOUD ? MUSIC_LOUD : s->loud < -MUSIC_LOUD ? -MUSIC_LOUD : s->loud;
        snprintf(p, sizeof p, "%s/%s/%s", root(), m->id, s->file);
        if (plain(s->file) && s3_ends(s->file, ".ogg") && s3_exists(p)) ++m->n;
        else fprintf(stderr, "mods: music pack %s has no %s, or it is not an .ogg\n", m->id, s->file);
      }
      ++N;
    } else {
      free(m->song);
    }
    free(json);
  }
  closedir(d);
  if (N) qsort(P, (size_t)N, sizeof *P, by_id);
  for (int i = 0; i < N; ++i) paths(i);
}

static int save(int i, const char *name, int lists) { /* (lists: 3 without the loudness, for an export) */
  music_pack *m = &P[i];
  char p[1400], tmp[1410];
  snprintf(p, sizeof p, "%s/%s", music_dir(i), name), snprintf(tmp, sizeof tmp, "%s.new", p);
  FILE *f = fopen(tmp, "w");
  if (!f) return -1;
  m->info.type = S3_MUSIC, m->info.car[0] = 0;
  fputs("{\n", f);
  s3_info_write(f, &m->info);
  if (m->cover[0]) fputs(",\n  \"cover\": ", f), s3_json_quote(f, m->cover);
  for (int list = 0; list < lists; ++list) {
    static const char *const KEY[4] = { "songs", "titles", "seconds", "loudness" };
    fprintf(f, ",\n  \"%s\": [", KEY[list]);
    for (int k = 0; k < m->n; ++k) {
      char secs[12];
      snprintf(secs, sizeof secs, "%d", list == 2 ? m->song[k].secs : m->song[k].loud);
      fputs(k ? ",\n    " : "\n    ", f), s3_json_quote(f, list == 0 ? m->song[k].file : list == 1 ? m->song[k].title : secs);
    }
    fputs("]", f);
  }
  fputs("\n}\n", f);
  const int bad = ferror(f) | fclose(f);
#ifdef _WIN32
  if (!bad) remove(p);
#endif
  if (bad || rename(tmp, p) != 0) {
    remove(tmp);
    return -1;
  }
  return 0;
}
int music_save(int i) { return save(i, "manifest.json", 4); }

int music_new(const char *name) {
  char base[48], id[56], p[1400];
  s3_slug(name, "music", base, sizeof base);
  for (int k = 1; k < 10000; ++k) {
    if (k == 1) snprintf(id, sizeof id, "%s", base);
    else snprintf(id, sizeof id, "%s_%d", base, k);
    snprintf(p, sizeof p, "%s/%s", root(), id);
    if (!s3_exists(p)) break;
  }
  if (!s3_dir()[0]) return -1;
  s3_mkdirs(p);
  if (!s3_is_dir(p)) return -1;
  void *more = realloc(P, sizeof *P * (size_t)(N + 1));
  if (!more) return -1;
  P = more;
  music_pack *m = &P[N];
  memset(m, 0, sizeof *m);
  strcpy(m->id, id);
  snprintf(m->info.name, sizeof m->info.name, "%s", name), s3_clean(m->info.name, sizeof m->info.name);
  if (!(m->song = calloc(MUSIC_SONGS, sizeof *m->song))) return -1;
  ++N;
  if (music_save(N - 1) != 0) return -1;
  music_scan();
  return music_find(id);
}

/* the songs waiting to be made .ogg, a few of them at a time, each into its pack in its turn: each a copy in mods/incoming, as what was chosen may be gone by then (a phone's is) */
static struct { char id[56], title[S3_TEXT(55)], from[1400]; int job; } *Q; /* (job: toogg.h's, -1 not yet; READY: an .ogg already, only in its turn) */
#define READY (-2)
static int nq, qdone, qcap; /* (qdone: how many of them are through since the list was last empty) */

int music_waiting(int i, int nth, const char **title, float *part) {
  int n = 0;
  for (int k = qdone; k < nq; ++k) {
    if (i >= 0 && strcmp(Q[k].id, P[i].id)) continue;
    if (n++ == nth) *title = Q[k].title, *part = Q[k].job < 0 ? 0 : toogg_part(Q[k].job);
  }
  return n;
}
/* an .ogg the player takes, moved into the pack: its last song */
static int song_in(int i, const char *from, const char *title, char *why, size_t n) {
  music_pack *m = &P[i];
  char base[64], to[1500], file[72];
  const float secs = bgm_seconds(from);
  if (secs < 0) return snprintf(why, n, "%.100s cannot be played: damaged", title), -1;
  s3_slug(title, "song", base, sizeof base);
  for (int k = 1; k < 10000; ++k) {
    if (k == 1) snprintf(file, sizeof file, "%s.ogg", base);
    else snprintf(file, sizeof file, "%s_%d.ogg", base, k);
    snprintf(to, sizeof to, "%s/%s", music_dir(i), file);
    if (!s3_exists(to)) break;
  }
  if (rename(from, to) != 0) return snprintf(why, n, "The mods folder cannot be written, or is full"), -1;
  music_song *s = &m->song[m->n++];
  strcpy(s->file, file), snprintf(s->title, sizeof s->title, "%s", title), s->secs = (int)(secs + 0.5f), s->loud = 0;
  paths(i);
  if (music_save(i) != 0) return snprintf(why, n, "The mods folder cannot be written, or is full"), -1;
  return 0;
}
int music_add(int i, const char *path, char *why, size_t n) {
  char title[S3_TEXT(55)], to[1400], dir[1200];
  const char *name = s3_base(path), *dot = strrchr(name, '.');
  static int count;
  int known = 0;
  if (P[i].n + music_waiting(i, -1, NULL, NULL) >= MUSIC_SONGS) return snprintf(why, n, "A pack holds %d songs", MUSIC_SONGS), -1;
  for (const char *k = MUSIC_KINDS; (k = strchr(k, '.')); ++k) {
    char e[8];
    known |= sscanf(k, "%7[^ ]", e) == 1 && s3_ends(path, e);
  }
  if (!known || !dot) return snprintf(why, n, MUSIC_NOT_ONE, name), -1;
  s3_title(path, title, sizeof title);
  size_t size;
  uint8_t *b = s3_read(path, &size, 256u << 20);
  if (!b) return snprintf(why, n, "%.100s cannot be read, or is over 256 MB", name), -1;
  snprintf(dir, sizeof dir, "%s/incoming", s3_dir());
  s3_mkdirs(dir);
  snprintf(to, sizeof to, "%s/song_%d%s", dir, ++count, dot);
  const int bad = s3_write(to, b, size) != 0;
  free(b);
  if (bad) return remove(to), snprintf(why, n, "The mods folder cannot be written, or is full"), -1;
  const int ready = bgm_seconds(to) >= 0;
  if (ready && qdone >= nq) { /* (one already: as it is) */
    if (song_in(i, to, title, why, n) == 0) return 0;
    remove(to);
    return -1;
  }
  void *more = nq < qcap ? Q : realloc(Q, sizeof *Q * (size_t)(qcap = nq + 32));
  if (!more) return remove(to), snprintf(why, n, "Out of memory"), -1;
  Q = more;
  snprintf(Q[nq].id, sizeof Q[nq].id, "%s", P[i].id), snprintf(Q[nq].title, sizeof Q[nq].title, "%s", title), snprintf(Q[nq].from, sizeof Q[nq].from, "%s", to), Q[nq].job = ready ? READY : -1;
  ++nq;
  return 1;
}
int music_convert(char *said, size_t n) {
  if (qdone >= nq) return 0;
  char to[1410];
  for (int k = qdone; k < nq; ++k) {
    if (Q[k].job != -1) continue;
    snprintf(to, sizeof to, "%s.ogg", Q[k].from);
    if ((Q[k].job = toogg_start(Q[k].from, to)) < 0) break;
  }
  if (Q[qdone].job == -1) return 0;
  const int ready = Q[qdone].job == READY;
  snprintf(to, sizeof to, "%s%s", Q[qdone].from, ready ? "" : ".ogg");
  const int state = ready ? TOOGG_DONE : toogg_state(Q[qdone].job), i = music_find(Q[qdone].id);
  if (state == TOOGG_BUSY) return 0;
  int bad = state != TOOGG_DONE;
  if (state == TOOGG_NONE) snprintf(said, n, MUSIC_NO_TOOL);
  else if (bad) snprintf(said, n, "%.100s cannot be read: damaged, protected, or no sound in it", Q[qdone].title);
  else if (i < 0) bad = 1, snprintf(said, n, "%.100s: its music pack is gone", Q[qdone].title);
  else if (!(bad = song_in(i, to, Q[qdone].title, said, n) != 0)) snprintf(said, n, "Added: %s", P[i].song[P[i].n - 1].title);
  if (!ready) toogg_free(Q[qdone].job);
  remove(Q[qdone].from), remove(to);
  const int gone = !Q[qdone].id[0]; /* (music_delete) */
  if (++qdone == nq) nq = qdone = 0;
  return gone ? 0 : bad ? -1 : 1;
}
void music_delete(int i) {
  int to = qdone;
  for (int k = qdone; k < nq; ++k) { /* (its songs still on their way too, or the next pack of that name would get them. One in work ends first, for nobody) */
    const int its = !strcmp(Q[k].id, P[i].id);
    if (its && Q[k].job < 0) { remove(Q[k].from); continue; }
    if (its) Q[k].id[0] = 0;
    Q[to++] = Q[k];
  }
  nq = to;
  if (qdone == nq) nq = qdone = 0;
  s3_remove(music_dir(i));
  music_scan();
}
float music_gain(void) {
  char now[BGM_NAME];
  bgm_current(now, sizeof now);
  for (int i = 0; i < N && strchr(now, '/'); ++i)
    for (int k = 0; k < P[i].n; ++k)
      if (P[i].path[k] && !strcmp(P[i].path[k], now)) return powf(10.0f, 0.05f * (float)P[i].song[k].loud);
  return 1.0f;
}
void music_remove(int i, int song) {
  music_pack *m = &P[i];
  if (song < 0 || song >= m->n) return;
  remove(m->path[song]);
  memmove(&m->song[song], &m->song[song + 1], sizeof *m->song * (size_t)(m->n - song - 1));
  --m->n;
  paths(i);
  music_save(i);
}

/* a picture's middle square, `side` pixels, each the mean of those under it */
static unsigned char *square(const unsigned char *px, int w, int h, int side) {
  const int s = w < h ? w : h, x0 = (w - s) / 2, y0 = (h - s) / 2;
  unsigned char *o = malloc((size_t)side * side * 4);
  for (int y = 0; o && y < side; ++y)
    for (int x = 0; x < side; ++x) {
      const int xa = x0 + x * s / side, xb = x0 + (x + 1) * s / side, ya = y0 + y * s / side, yb = y0 + (y + 1) * s / side;
      long sum[4] = { 0 }, n = 0;
      for (int j = ya; j < yb || j == ya; ++j)
        for (int k = xa; k < xb || k == xa; ++k, ++n)
          for (int c = 0; c < 4; ++c) sum[c] += px[((size_t)j * w + k) * 4 + c];
      for (int c = 0; c < 4; ++c) o[((size_t)y * side + x) * 4 + c] = (unsigned char)(sum[c] / n);
    }
  return o;
}
int music_set_cover(int i, const void *bytes, size_t n) {
  int w, h;
  char p[1400];
  unsigned char *px = hud_picture(bytes, n, &w, &h), *sq = px ? square(px, w, h, MUSIC_COVER) : NULL;
  size_t size = 0;
  uint8_t *png = sq ? s3_png(sq, MUSIC_COVER, MUSIC_COVER, 0, &size) : NULL;
  free(px), free(sq);
  if (!png) return -1;
  if (P[i].cover[0]) snprintf(p, sizeof p, "%s/%s", music_dir(i), P[i].cover), remove(p);
  strcpy(P[i].cover, "cover.png");
  snprintf(p, sizeof p, "%s/cover.png", music_dir(i));
  const int bad = s3_write(p, png, size) != 0;
  free(png);
  if (P[i].tex) glDeleteTextures(1, &P[i].tex);
  P[i].tex = 0, P[i].tex_tried = 0;
  return bad ? -1 : music_save(i);
}
uint32_t music_cover(int i) {
  music_pack *m = &P[i];
  if (m->tex_tried || !m->cover[0]) return m->tex;
  m->tex_tried = 1;
  char p[1400];
  int w, h;
  size_t n;
  snprintf(p, sizeof p, "%s/%s", music_dir(i), m->cover);
  uint8_t *b = s3_read(p, &n, 32u << 20);
  unsigned char *px = b ? hud_picture(b, n, &w, &h) : NULL, *sq = px ? square(px, w, h, MUSIC_COVER) : NULL;
  if (sq) m->tex = hud_picture_tex(sq, MUSIC_COVER, MUSIC_COVER);
  free(b), free(px), free(sq);
  return m->tex;
}

int music_export(int i, const char *to, char *why, size_t n) {
  music_pack *m = &P[i];
  if (music_waiting(i, -1, NULL, NULL)) return snprintf(why, n, "Its songs are still being converted: a moment"), -1;
  if (!m->n) return snprintf(why, n, "The pack has no song yet"), -1;
  if (save(i, "export.json", 3) != 0) return snprintf(why, n, "The mods folder cannot be written"), -1;
  char man[1400], cover[1400];
  const char *paths_[MUSIC_SONGS + 2], *names[MUSIC_SONGS + 2];
  int k = 0;
  snprintf(man, sizeof man, "%s/export.json", music_dir(i));
  paths_[k] = man, names[k++] = "manifest.json";
  snprintf(cover, sizeof cover, "%s/%s", music_dir(i), m->cover);
  if (m->cover[0] && s3_exists(cover)) paths_[k] = cover, names[k++] = m->cover;
  for (int s = 0; s < m->n; ++s) paths_[k] = m->path[s], names[k++] = m->song[s].file;
  const int bad = s3_pack(to, paths_, names, k, why, n);
  return remove(man), bad;
}
