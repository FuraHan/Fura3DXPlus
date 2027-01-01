/* Photo and video capture for the Free Cam: see capture.h. */
#ifndef FURA_LITE
#include "capture.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <zlib.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#define popen _popen
#define pclose _pclose
#else
#include <signal.h>
#define MKDIR(p) mkdir(p, 0755)
#endif

#include "gl.h"

#if defined(__SWITCH__) || defined(__ANDROID__)
#define CAN_RECORD 0 /* (their save folders and an encoder: later) */
#define popen(c, m) ((FILE *)0) /* (no pipes in libnx) */
#define pclose(f) 0
#else
#define CAN_RECORD 1
#endif

/* The platform's gallery export of a saved photo (main_switch.c: the Album; main_android.c: the gallery): the PNG's path and the frame it came from (bottom-up RGBA).
 * 1 done, 0 the system refused; a platform without one leaves it unset (a desktop: the file in the save folder is all there is). */
int platform_gallery_photo(const char *png_path, const unsigned char *rgba, int w, int h) __attribute__((weak));

static struct {
  int rec, frames, seq, w, h; /* (w, h: the recording's size) */
  FILE *pipe;
  char dir[1200]; /* a frame folder (no ffmpeg) */
  double acc;
  unsigned char *buf;
  size_t cap;
} C;

static void be32(unsigned char *p, uint32_t v) { p[0] = (unsigned char)(v >> 24), p[1] = (unsigned char)(v >> 16), p[2] = (unsigned char)(v >> 8), p[3] = (unsigned char)v; }
static void chunk(FILE *f, const char *type, const unsigned char *d, uint32_t n) {
  unsigned char h[8];
  be32(h, n);
  memcpy(h + 4, type, 4);
  fwrite(h, 1, 8, f);
  if (n) fwrite(d, 1, n, f);
  uLong crc = crc32(0, (const Bytef *)type, 4);
  if (n) crc = crc32(crc, d, n);
  unsigned char c[4];
  be32(c, (uint32_t)crc);
  fwrite(c, 1, 4, f);
}
/* a PNG (RGB) from bottom-up RGBA rows, at a zlib level (1 fast for frame folders, 6 for photos) */
static int png_write(const char *path, const unsigned char *rgba, int w, int h, int level) {
  const size_t row = (size_t)w * 3 + 1;
  unsigned char *raw = malloc(row * (size_t)h);
  if (!raw) return -1;
  for (int y = 0; y < h; ++y) {
    unsigned char *o = raw + row * (size_t)y;
    const unsigned char *s = rgba + (size_t)(h - 1 - y) * (size_t)w * 4;
    *o++ = 0;
    for (int x = 0; x < w; ++x) o[3 * x] = s[4 * x], o[3 * x + 1] = s[4 * x + 1], o[3 * x + 2] = s[4 * x + 2];
  }
  uLongf zn = compressBound((uLong)(row * (size_t)h));
  unsigned char *z = malloc(zn);
  if (!z || compress2(z, &zn, raw, (uLong)(row * (size_t)h), level) != Z_OK) {
    free(raw), free(z);
    return -1;
  }
  FILE *f = fopen(path, "wb");
  int ok = f != NULL;
  if (f) {
    static const unsigned char sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
    unsigned char ihdr[13];
    be32(ihdr, (uint32_t)w), be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8, ihdr[9] = 2, ihdr[10] = 0, ihdr[11] = 0, ihdr[12] = 0;
    fwrite(sig, 1, 8, f);
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (uint32_t)zn);
    chunk(f, "IEND", NULL, 0);
    ok = !ferror(f);
    ok = fclose(f) == 0 && ok;
    if (!ok) remove(path); /* (a full disk: no half picture) */
  }
  free(raw), free(z);
  return ok ? 0 : -1;
}

static int make_dirs(const char *save, char *photos, size_t np, char *videos, size_t nv) {
  char d[1100];
  snprintf(d, sizeof d, "%s/captures", save);
  MKDIR(d);
  snprintf(photos, np, "%s/captures/photos", save);
  snprintf(videos, nv, "%s/captures/videos", save);
  MKDIR(photos);
  MKDIR(videos);
  struct stat st;
  return stat(photos, &st) == 0 && stat(videos, &st) == 0;
}
static void stamp(char *s, size_t n) {
  time_t t = time(NULL);
  struct tm tmv;
#ifdef _WIN32
  localtime_s(&tmv, &t);
#else
  localtime_r(&t, &tmv);
#endif
  strftime(s, n, "%Y%m%d_%H%M%S", &tmv);
}
static int have_ffmpeg(void) {
  static int ok = -1;
  if (ok < 0) {
#ifdef _WIN32
    ok = system("ffmpeg -version >NUL 2>&1") == 0;
#else
    ok = system("ffmpeg -version >/dev/null 2>&1") == 0;
#endif
  }
  return ok;
}
static int read_frame(int w, int h) {
  const size_t need = (size_t)w * (size_t)h * 4;
  if (need > C.cap) {
    unsigned char *b = realloc(C.buf, need);
    if (!b) return 0;
    C.buf = b, C.cap = need;
  }
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, C.buf);
  return 1;
}

void capture_stop(void) {
  if (!C.rec) return;
  if (C.pipe) pclose(C.pipe);
  fprintf(stderr, "capture: recording ended, %d frames (%.1f s)\n", C.frames, C.frames / 60.0);
  C.pipe = NULL, C.rec = 0;
}
int capture_recording(float *secs) {
  if (secs) *secs = (float)C.frames / 60.0f;
  return C.rec;
}

static const char *rec_start(const char *save, int w, int h) {
  if (!CAN_RECORD) return "RECORDING IS PC ONLY FOR NOW";
  char photos[1200], videos[1200], ts[32], path[1300];
  if (!make_dirs(save, photos, sizeof photos, videos, sizeof videos)) return "CANNOT MAKE THE CAPTURES FOLDER";
  stamp(ts, sizeof ts);
  C.w = w, C.h = h;
  C.frames = 0, C.acc = 0.0, C.seq = 0, C.pipe = NULL, C.dir[0] = 0;
  if (have_ffmpeg()) {
    char cmd[2600];
    snprintf(path, sizeof path, "%s/video_%s.mp4", videos, ts);
    snprintf(cmd, sizeof cmd,
             "ffmpeg -loglevel error -y -f rawvideo -pixel_format rgba -video_size %dx%d -framerate 60 -i - "
             "-vf \"vflip,scale=trunc(iw/2)*2:trunc(ih/2)*2\" -c:v libx264 -preset ultrafast -crf 20 -pix_fmt yuv420p \"%s\"",
             w, h, path);
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN); /* (an ffmpeg that dies must not take the game with it) */
#endif
    C.pipe = popen(cmd, "w");
    if (C.pipe) {
      C.rec = 1;
      fprintf(stderr, "capture: recording to %s\n", path);
      return "RECORDING";
    }
  }
  snprintf(C.dir, sizeof C.dir, "%s/video_%s", videos, ts);
  MKDIR(C.dir);
  C.rec = 1;
  fprintf(stderr, "capture: no ffmpeg, recording PNG frames to %s\n", C.dir);
  return "RECORDING FRAMES (NO FFMPEG)";
}

const char *capture_service(const char *save, int w, int h, float dt, int photo, int rec_toggle) {
  const char *msg = NULL;
  if (photo) {
    char photos[1200], videos[1200], ts[32], path[1300];
    if (!make_dirs(save, photos, sizeof photos, videos, sizeof videos)) msg = "CANNOT MAKE THE CAPTURES FOLDER";
    else if (!read_frame(w, h)) msg = "PHOTO FAILED";
    else {
      stamp(ts, sizeof ts);
      snprintf(path, sizeof path, "%s/photo_%s.png", photos, ts);
      for (int n = 2; n < 100; ++n) { /* (two in a second) */
        struct stat st;
        if (stat(path, &st) != 0) break;
        snprintf(path, sizeof path, "%s/photo_%s_%d.png", photos, ts, n);
      }
      if (png_write(path, C.buf, w, h, 6) == 0) {
        fprintf(stderr, "capture: photo %s\n", path), msg = "PHOTO SAVED";
        if (platform_gallery_photo) msg = platform_gallery_photo(path, C.buf, w, h) ? "PHOTO SAVED TO THE GALLERY" : "PHOTO SAVED (NOT IN THE GALLERY)";
      } else msg = "PHOTO FAILED";
    }
  }
  if (rec_toggle) {
    if (C.rec) capture_stop(), msg = "RECORDING SAVED";
    else msg = rec_start(save, w, h);
  }
  if (C.rec && (w != C.w || h != C.h)) capture_stop(), msg = "RECORDING SAVED: THE WINDOW'S SIZE CHANGED"; /* (a video has one size) */
  if (C.rec) { /* a frame every 60th of a second of real time: copies when the game runs slower, none when faster */
    C.acc += dt > 0.1f ? 0.1f : dt;
    int n = 0;
    while (C.acc >= 1.0 / 60.0 && n < 3) C.acc -= 1.0 / 60.0, ++n;
    if (n && read_frame(w, h)) {
      for (int i = 0; i < n; ++i) {
        if (C.pipe) {
          if (fwrite(C.buf, 1, (size_t)w * (size_t)h * 4, C.pipe) != (size_t)w * (size_t)h * 4) {
            capture_stop();
            msg = "RECORDING STOPPED: ENCODER CLOSED";
            break;
          }
        } else {
          char path[1300];
          snprintf(path, sizeof path, "%s/frame_%05d.png", C.dir, ++C.seq);
          if (png_write(path, C.buf, w, h, 1) != 0) {
            capture_stop();
            msg = "RECORDING STOPPED: A FRAME COULD NOT BE WRITTEN";
            break;
          }
        }
        ++C.frames;
      }
    }
  }
  return msg;
}
#endif
