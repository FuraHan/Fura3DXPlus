/* A song as an .ogg (toogg.h) */
#include "toogg.h"

#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "s3mod.h"

static struct { char from[1500], to[1500]; int used, state; float part, secs; int looked; } J[TOOGG_JOBS]; /* (part: how far it is; secs: how long the song is; both as far as known) */

/* TOOGG_WRITER alone: the writer without Android's decoders (test/song_test.c) */
#if defined(__ANDROID__) || defined(TOOGG_WRITER)
#include <vorbis/vorbisenc.h>

/* ---- the writer: two channels of 16 bits at 22050 to 48000 a second, about 128 kbit/s as the arcade's songs are ---- */
typedef struct {
  FILE *f;
  int rate, fold, stretch, bad; /* (fold: a file past 48000 a second, that many of its frames as one; stretch: one under 22050, each that many times) */
  long long left;
  int sum[2], n;
  short last[2];
  vorbis_info vi;
  vorbis_comment vc;
  vorbis_dsp_state v;
  vorbis_block vb;
  ogg_stream_state os;
} ogg_out;

static void pages(ogg_out *o, int all) {
  ogg_page p;
  while (all ? ogg_stream_flush(&o->os, &p) : ogg_stream_pageout(&o->os, &p))
    o->bad |= fwrite(p.header, 1, (size_t)p.header_len, o->f) != (size_t)p.header_len || fwrite(p.body, 1, (size_t)p.body_len, o->f) != (size_t)p.body_len;
}
static int ogg_open(ogg_out *o, const char *path, int rate) {
  memset(o, 0, sizeof *o);
  if (rate < 4000 || rate > 768000) return -1;
  for (o->fold = 1; rate / o->fold > 48000;) ++o->fold;
  for (o->stretch = 1; rate * o->stretch < 22050;) ++o->stretch;
  o->rate = rate / o->fold * o->stretch, o->left = (long long)TOOGG_SECS * o->rate;
  vorbis_info_init(&o->vi);
  if (vorbis_encode_init_vbr(&o->vi, 2, o->rate, 0.4f) != 0 || !(o->f = fopen(path, "wb"))) return vorbis_info_clear(&o->vi), -1;
  vorbis_comment_init(&o->vc), vorbis_analysis_init(&o->v, &o->vi), vorbis_block_init(&o->v, &o->vb), ogg_stream_init(&o->os, 1);
  ogg_packet h[3];
  vorbis_analysis_headerout(&o->v, &o->vc, &h[0], &h[1], &h[2]);
  for (int i = 0; i < 3; ++i) ogg_stream_packetin(&o->os, &h[i]);
  pages(o, 1);
  return 0;
}
static void encoded(ogg_out *o) {
  while (vorbis_analysis_blockout(&o->v, &o->vb) == 1) {
    ogg_packet p;
    vorbis_analysis(&o->vb, NULL), vorbis_bitrate_addblock(&o->vb);
    while (vorbis_bitrate_flushpacket(&o->v, &p)) ogg_stream_packetin(&o->os, &p), pages(o, 0);
  }
}
/* n frames of ch channels: one is both, past two the front pair */
static void ogg_write(ogg_out *o, const short *s, int n, int ch) {
  while (n > 0 && o->left > 0) {
    const int k = n < 1024 ? n : 1024;
    float **b = vorbis_analysis_buffer(&o->v, k * o->stretch);
    int m = 0;
    for (int i = 0; i < k; ++i, s += ch) {
      o->sum[0] += s[0], o->sum[1] += s[ch > 1];
      if (++o->n < o->fold) continue;
      for (int c = 0; c < 2; ++c) {
        const short now = (short)(o->sum[c] / o->fold);
        for (int j = 0; j < o->stretch; ++j) b[c][m + j] = (float)(o->last[c] + (now - o->last[c]) * (j + 1) / o->stretch) / 32768.0f;
        o->last[c] = now, o->sum[c] = 0;
      }
      m += o->stretch, o->n = 0;
    }
    if (m > o->left) m = (int)o->left;
    n -= k, o->left -= m;
    if (m) vorbis_analysis_wrote(&o->v, m), encoded(o);
  }
}
static int ogg_done(ogg_out *o) {
  vorbis_analysis_wrote(&o->v, 0), encoded(o), pages(o, 1);
  ogg_stream_clear(&o->os), vorbis_block_clear(&o->vb), vorbis_dsp_clear(&o->v), vorbis_comment_clear(&o->vc), vorbis_info_clear(&o->vi);
  return (fclose(o->f) != 0) | o->bad ? -1 : 0;
}
#endif

#ifdef __ANDROID__
/* ---- Android's own decoders ---- */
#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <sys/stat.h>
#include <unistd.h>

static int convert(int job) {
  const char *from = J[job].from, *to = J[job].to;
  int64_t all_us = 0;
  int r = TOOGG_BAD, rate = 0, ch = 0, kind = 2 /* 16 bits; 4: floats */, open_ = 0, fed = 0, idle = 0;
  const int fd = open(from, O_RDONLY);
  struct stat st;
  if (fd < 0 || fstat(fd, &st) != 0) return fd < 0 ? r : (close(fd), r);
  AMediaExtractor *ex = AMediaExtractor_new();
  AMediaCodec *co = NULL;
  ogg_out o;
  short *pcm = malloc(8192 * sizeof *pcm);
  if (pcm && AMediaExtractor_setDataSourceFd(ex, fd, 0, st.st_size) == AMEDIA_OK)
    for (size_t i = 0; i < AMediaExtractor_getTrackCount(ex) && !co; ++i) {
      AMediaFormat *f = AMediaExtractor_getTrackFormat(ex, i);
      const char *mime = NULL;
      if (AMediaFormat_getString(f, AMEDIAFORMAT_KEY_MIME, &mime) && !strncmp(mime, "audio/", 6) && (co = AMediaCodec_createDecoderByType(mime))) {
        AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, &rate), AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &ch), AMediaFormat_getInt64(f, AMEDIAFORMAT_KEY_DURATION, &all_us);
        if (AMediaCodec_configure(co, f, NULL, NULL, 0) != AMEDIA_OK || AMediaCodec_start(co) != AMEDIA_OK) AMediaCodec_delete(co), co = NULL;
        else AMediaExtractor_selectTrack(ex, i);
      }
      AMediaFormat_delete(f);
    }
  while (co && idle < 500) { /* (5 seconds with nothing in or out: the decoder has given up) */
    ssize_t b = fed ? -1 : AMediaCodec_dequeueInputBuffer(co, 0);
    if (b >= 0) {
      size_t room = 0;
      uint8_t *in = AMediaCodec_getInputBuffer(co, (size_t)b, &room);
      const ssize_t n = in ? AMediaExtractor_readSampleData(ex, in, room) : -1;
      fed = n < 0, idle = 0;
      AMediaCodec_queueInputBuffer(co, (size_t)b, 0, n < 0 ? 0 : (size_t)n, n < 0 ? 0 : (uint64_t)AMediaExtractor_getSampleTime(ex), n < 0 ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0);
      AMediaExtractor_advance(ex);
    }
    AMediaCodecBufferInfo info;
    b = AMediaCodec_dequeueOutputBuffer(co, &info, 10000);
    if (b == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
      AMediaFormat *f = AMediaCodec_getOutputFormat(co);
      int was = rate;
      AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, &rate), AMediaFormat_getInt32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &ch), AMediaFormat_getInt32(f, "pcm-encoding", &kind);
      AMediaFormat_delete(f);
      if ((open_ && rate != was) || (kind != 2 && kind != 4)) break;
      continue;
    }
    if (b < 0) {
      if (b != AMEDIACODEC_INFO_TRY_AGAIN_LATER && b != AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) break;
      ++idle;
      continue;
    }
    idle = 0;
    if (all_us > 0) J[job].part = fminf((float)info.presentationTimeUs / (float)all_us, 1.0f);
    size_t room = 0;
    const uint8_t *out = AMediaCodec_getOutputBuffer(co, (size_t)b, &room);
    if (out && info.size > 0 && ch > 0 && ch <= 16) {
      if (!open_ && !(open_ = ogg_open(&o, to, rate) == 0)) break;
      const int step = kind == 4 ? 4 : 2, all = info.size / step / ch, most = 8192 / ch;
      for (int at = 0; at < all; at += most) {
        const int n = all - at < most ? all - at : most;
        const uint8_t *p = out + info.offset + (size_t)at * (size_t)(ch * step);
        for (int i = 0; i < n * ch; ++i) {
          float v;
          if (step == 2) memcpy(&pcm[i], p + 2 * i, 2);
          else memcpy(&v, p + 4 * i, 4), pcm[i] = (short)(v >= 1.0f ? 32767 : v > -1.0f ? v * 32767.0f : -32768);
        }
        ogg_write(&o, pcm, n, ch);
      }
    }
    AMediaCodec_releaseOutputBuffer(co, (size_t)b, 0);
    if ((info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) || (open_ && o.left <= 0)) {
      r = open_ ? TOOGG_DONE : TOOGG_BAD;
      break;
    }
  }
  if (open_ && ogg_done(&o) != 0) r = TOOGG_BAD;
  if (co) AMediaCodec_stop(co), AMediaCodec_delete(co);
  AMediaExtractor_delete(ex);
  free(pcm), close(fd);
  return r;
}

#elif defined(__SWITCH__)
/* ---- the Switch: nothing to convert with (an .ogg the player takes needs none) ---- */
static int convert(int job) { return (void)job, TOOGG_NONE; }
#else
/* ---- ffmpeg ---- */
#include <dirent.h>
#ifdef _WIN32
#include <windows.h>
#define EXE "ffmpeg.exe"
/* its exit code, -1 it cannot be started; what it says goes into log */
static int run(const char *const *a, const char *log) {
  char cmd[8192] = "";
  size_t n = 0;
  for (; *a && n < sizeof cmd; ++a) n += (size_t)snprintf(cmd + n, sizeof cmd - n, "\"%s\" ", *a); /* (no path here has a " or ends in a \) */
  SECURITY_ATTRIBUTES pass = { sizeof pass, NULL, TRUE };
  STARTUPINFOA si = { sizeof si };
  PROCESS_INFORMATION pi;
  DWORD code = 1;
  HANDLE out = CreateFileA(log, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &pass, CREATE_ALWAYS, 0, NULL);
  if (out != INVALID_HANDLE_VALUE) si.dwFlags = STARTF_USESTDHANDLES, si.hStdError = si.hStdOutput = out;
  const int on = n < sizeof cmd && CreateProcessA(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, NULL, NULL, &si, &pi);
  if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
  if (!on) return -1;
  WaitForSingleObject(pi.hProcess, INFINITE), GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
  return (int)code;
}
#else
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#define EXE "ffmpeg"
extern char **environ;
static int run(const char *const *a, const char *log) {
  pid_t pid;
  int st;
  posix_spawn_file_actions_t f;
  if (posix_spawn_file_actions_init(&f) != 0) return -1;
  posix_spawn_file_actions_addopen(&f, 2, log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  st = posix_spawnp(&pid, a[0], &f, NULL, (char *const *)a, environ);
  posix_spawn_file_actions_destroy(&f);
  if (st != 0) return -1;
  if (waitpid(pid, &st, 0) != pid || !WIFEXITED(st)) return 1;
  return WEXITSTATUS(st) == 127 ? -1 : WEXITSTATUS(st);
}
#endif
/* the copy the setup made for itself (build.py setup_ffmpeg), beside the game's folder: <ffmpeg>/<its version>/bin */
static const char *setups_own(char p[1700]) {
  char dir[1300];
  snprintf(dir, sizeof dir, "%s/../../.super3dx/ffmpeg", s3_dir());
  DIR *d = opendir(dir);
  p[0] = 0;
  for (struct dirent *e; d && !p[0] && (e = readdir(d));) {
    snprintf(p, 1700, "%s/%s/bin/" EXE, dir, e->d_name);
    if (e->d_name[0] == '.' || !s3_exists(p)) p[0] = 0;
  }
  if (d) closedir(d);
  return p;
}
static char *log_of(int job, char p[1510]) { return snprintf(p, 1510, "%s.log", J[job].to), p; }
static int convert(int job) {
  char own_exe[1700], secs[12], log[1510];
  const char *from = J[job].from, *to = J[job].to, *exe[3] = { getenv("FFMPEG"), EXE, setups_own(own_exe) };
  log_of(job, log);
  snprintf(secs, sizeof secs, "%d", TOOGG_SECS);
  int any = 0;
  for (int i = 0; i < 3; ++i)
    for (int own = 0; exe[i] && exe[i][0] && own < 2; ++own) { /* (ffmpeg 9 can be without libvorbis: its own encoder then, as tools/pipeline.py does) */
      const char *a[] = { exe[i], "-nostdin", "-hide_banner", "-y", "-v", "info", "-stats", "-protocol_whitelist", "file", "-i", from, "-map", "0:a:0", "-map_metadata", "-1", "-t", secs, "-ar", "44100", "-ac", "2",
                          "-c:a", own ? "vorbis" : "libvorbis", "-strict", "-2", "-q:a", "4", "-f", "ogg", to, NULL };
      const int r = run(a, log);
      if (r < 0) break;
      any = 1;
      if (r == 0) return TOOGG_DONE;
    }
  return any ? TOOGG_BAD : TOOGG_NONE;
}
#endif

/* ---- the threads ---- */
static int cpus(void) {
#ifdef _WIN32
  SYSTEM_INFO i;
  GetSystemInfo(&i);
  return (int)i.dwNumberOfProcessors;
#elif defined(__SWITCH__)
  return 1;
#else
  return (int)sysconf(_SC_NPROCESSORS_ONLN);
#endif
}
static void *work(void *arg) {
  const int job = (int)(intptr_t)arg, r = convert(job);
  if (r != TOOGG_DONE) remove(J[job].to);
  __atomic_store_n(&J[job].state, r, __ATOMIC_RELEASE);
  return NULL;
}
int toogg_state(int job) { return __atomic_load_n(&J[job].state, __ATOMIC_ACQUIRE); }
int toogg_start(const char *from, const char *to) {
  pthread_t t;
  const int cores = cpus();
  int at = -1, on = 0;
  for (int i = 0; i < TOOGG_JOBS; ++i) {
    on += J[i].used;
    if (!J[i].used && at < 0) at = i;
  }
  if (at < 0 || (on && on >= cores / 2)) return -1;
  memset(&J[at], 0, sizeof J[at]);
  snprintf(J[at].from, sizeof J[at].from, "%s", from), snprintf(J[at].to, sizeof J[at].to, "%s", to);
  J[at].used = 1, J[at].state = TOOGG_BUSY;
  if (pthread_create(&t, NULL, work, (void *)(intptr_t)at) != 0) return J[at].state = TOOGG_BAD, at;
  pthread_detach(t);
  return at;
}
float toogg_part(int job) {
  if (toogg_state(job) != TOOGG_BUSY) return 1;
#if !defined(__ANDROID__) && !defined(__SWITCH__) /* (what ffmpeg has said so far: "Duration: 00:03:25.10" at the start, then "time=00:01:02.33" now and then) */
  if (J[job].looked++ % 12 == 0) {
    char p[1510];
    int h, m;
    float s;
    char *b = (char *)s3_read(log_of(job, p), NULL, 1u << 20);
    const char *d = b ? strstr(b, "Duration: ") : NULL, *t = NULL;
    for (const char *k = b; k && (k = strstr(k, "time=")); ++k) t = k;
    if (d && sscanf(d + 10, "%d:%d:%f", &h, &m, &s) == 3) J[job].secs = fminf((float)(h * 3600 + m * 60) + s, (float)TOOGG_SECS);
    if (t && J[job].secs > 0 && sscanf(t + 5, "%d:%d:%f", &h, &m, &s) == 3) J[job].part = fminf(((float)(h * 3600 + m * 60) + s) / J[job].secs, 1.0f);
    free(b);
  }
#endif
  return J[job].part;
}
void toogg_free(int job) {
#if !defined(__ANDROID__) && !defined(__SWITCH__)
  char p[1510];
  remove(log_of(job, p));
#endif
  J[job].used = 0;
}
