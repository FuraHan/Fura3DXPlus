/* The songs of music packs (src/toogg.c, platform/sdl2/bgm.c): the first file is the song as a .wav of 44100 a second with two channels, the others the same one in other
 * kinds. Each is made an .ogg and has to come out of the player as long, as loud and at the same place. Then the .ogg is cut off and changed at random, which must not
 * crash the player (build with the sanitizers) or hang it.
 *
 *   ffmpeg -f lavfi -i "aevalsrc='0.3*sin(2*PI*t*(200+90*t))|0.3*sin(2*PI*t*(900-70*t))':s=44100:d=5" song.wav
 *   for k in m4a aac opus ogg flac aiff; do ffmpeg -i song.wav -ar 48000 song.$k; done; ffmpeg -i song.wav -b:a 256k song.mp3; ffmpeg -i song.wav -c:a alac alac.m4a; ffmpeg -i song.wav -c:a flac flac.oga
 *   cc -g -O1 -std=gnu99 -w -fsanitize=address -Isrc -Iplatform/sdl2 -Ithird_party/stb $(sdl2-config --cflags) test/song_test.c src/s3mod.c src/cardkey.c $(sdl2-config --libs) -lz -lm -o song_test
 *   ./song_test song.wav song.m4a song.aac song.opus song.ogg song.mp3 song.flac song.aiff alac.m4a flac.oga
 *
 * Android's writer (libvorbis) alone, on a PC that has the library: -DTOOGG_WRITER and -lvorbisenc -lvorbis -logg; the other files are .wav of any rate then.
 */
#include "../platform/sdl2/bgm.c"
#include "../src/toogg.c"
#include <time.h>
#include <unistd.h>

static int bad;
/* the kinds that do not say where the song starts and ends */
static int loose_kind(const char *p) {
  const char *e = strrchr(p, '.');
  return e && (!strcmp(e, ".mp3") || !strcmp(e, ".aac"));
}
static short *wav(const char *path, int *n, int *rate, int *ch) {
  size_t size;
  uint8_t *b = s3_read(path, &size, 1u << 28);
  for (size_t at = 12; b && at + 8 < size; ) {
    unsigned len;
    memcpy(&len, b + at + 4, 4);
    if (!memcmp(b + at, "fmt ", 4)) *ch = b[at + 10], memcpy(rate, b + at + 12, 4);
    if (!memcmp(b + at, "data", 4)) return *n = (int)((size - at - 8 < len ? size - at - 8 : len) / 2 / *ch), (short *)(b + at + 8);
    at += 8 + len;
  }
  return NULL;
}
static short *whole(const char *path, int *n) {
  char at[1000];
  *n = 0;
  snprintf(at, sizeof at, "%s%s", strchr(path, '/') ? "" : "./", path); /* (one without a / is the arcade's, by its name) */
  return bgm_seconds(at) > 0 ? decode_full(at, n) : NULL;
}
static int to_ogg(const char *from, const char *to) {
#ifdef TOOGG_WRITER
  ogg_out o;
  int n, rate, ch;
  const short *s = wav(from, &n, &rate, &ch);
  if (!s || ogg_open(&o, to, rate) != 0) return TOOGG_BAD;
  for (int at = 0; at < n; at += 700) ogg_write(&o, s + at * ch, n - at < 700 ? n - at : 700, ch);
  return ogg_done(&o) == 0 ? TOOGG_DONE : TOOGG_BAD;
#endif
  const int job = toogg_start(from, to);
  float part = 0;
  for (int k = 0; toogg_state(job) == TOOGG_BUSY; ++k, usleep(1000)) {
    const float now = toogg_part(job);
    if (now < part || now > 1) printf("BAD %s: %.2f of it, then %.2f\n", from, part, now), ++bad;
    part = now;
  }
  const int r = toogg_state(job);
  return toogg_free(job), r;
}
/* how alike two seconds of b, `lag` later, and a are (1: the same), and how much louder b is */
static double alike(const short *a, const short *b, int at, int lag, double *loud) {
  double ab = 0, aa = 1, bb = 1;
  for (int i = 2 * at; i < 2 * (at + 2 * OUT_RATE); ++i) ab += (double)a[i] * b[i + 2 * lag], aa += (double)a[i] * a[i], bb += (double)b[i + 2 * lag] * b[i + 2 * lag];
  *loud = sqrt(bb / aa);
  return ab / sqrt(aa * bb);
}

int main(int argc, char **argv) {
  setvbuf(stdout, NULL, _IONBF, 0);
  if (argc < 2) return fprintf(stderr, "song_test <song.wav> [the same song in other files ...]\n"), 2;
  int n0, n, rate, ch;
  short *a = wav(argv[1], &n0, &rate, &ch);
  if (!a || n0 < 4 * OUT_RATE || rate != OUT_RATE || ch != 2) return fprintf(stderr, "%s: not a .wav of 44100 a second, two channels and four seconds or more\n", argv[1]), 2;
  for (int k = 1; k < argc; ++k) {
    const int r = to_ogg(argv[k], k == 1 ? "song_test.ogg" : "song_test2.ogg");
    short *b = r == TOOGG_DONE ? whole(k == 1 ? "song_test.ogg" : "song_test2.ogg", &n) : NULL;
    double best = -2, loud = 0, l;
    int lag = 0;
    /* (an .mp3 or bare .aac has the coder's silence before and behind the song: up to a tenth of a second) */
    for (int g = -4600; b && g <= 4600; ++g) {
      if (OUT_RATE + g < 0 || 3 * OUT_RATE + g > n) continue;
      const double v = alike(a, b, OUT_RATE, g, &l);
      if (v > best) best = v, lag = g, loud = l;
    }
    const int loose = loose_kind(argv[k]), ok = b && best > 0.98 && loud > 0.96 && loud < 1.04 && abs(n - n0) < (loose ? 9200 : 150) && abs(lag) < (loose ? 4600 : 25);
    printf("%s %-24s %7.3f s, alike %.4f, level %.3f, %d frames later\n", ok ? "ok " : "BAD", argv[k], n / (double)OUT_RATE, best, loud, lag);
    bad += !ok;
    free(b);
  }
  FILE *f = fopen("song_test2.ogg", "wb");
  fputs("this is no song", f), fclose(f);
#ifndef TOOGG_WRITER
  const int no = to_ogg("song_test2.ogg", "song_test3.ogg");
  if (no != TOOGG_BAD || s3_exists("song_test3.ogg")) puts("BAD a file that is no song was taken"), ++bad;
#endif
  srand(1);
  const clock_t t0 = clock();
  int tries = 0, played = 0;
  static unsigned char good[1 << 17], buf[1 << 17];
  f = fopen("song_test.ogg", "rb");
  const size_t all = fread(good, 1, sizeof good, f);
  fclose(f);
  for (; clock() - t0 < 20 * CLOCKS_PER_SEC; ++tries) {
    size_t size = all;
    memcpy(buf, good, all);
    if (rand() % 3 == 0) size = (size_t)rand() % size;
    for (int i = rand() % 40; i > 0 && size; --i) buf[(size_t)rand() % (i & 1 ? size : size < 5000 ? size : 5000)] = (unsigned char)rand();
    if (!(f = fopen("song_test2.ogg", "wb"))) return 2;
    fwrite(buf, 1, size, f), fclose(f);
    short *b = whole("song_test2.ogg", &n);
    played += b != NULL;
    free(b);
  }
  remove("song_test.ogg"), remove("song_test2.ogg");
  printf("%d damaged files, %d of them still played\n%s\n", tries, played, bad ? "FAILED" : "all passed");
  return bad != 0;
}
