/* music.c: the player's music packs, mods/music/<id>/: a manifest.json (src/s3mod.h) with the songs' files and titles in their order, the songs beside
 * it and a cover. Each is one more BGM SOUND SOURCE after the arcade's three. */
#ifndef MUSIC_H
#define MUSIC_H

#include <stdint.h>

#include "s3mod.h"

#define MUSIC_SONGS 60
/* the songs it takes, by their endings; in the pack each is an .ogg (toogg.h) */
#ifdef __SWITCH__ /* (nothing there to convert the others with) */
#define MUSIC_KINDS "*.ogg"
#define MUSIC_WORDS ".ogg files, as a PC or a phone makes them. The pack gets its own copy."
#else
#define MUSIC_KINDS "*.mp3 *.m4a *.flac *.ogg *.opus *.wav *.aac *.mp4 *.oga *.aiff *.aif *.wma"
#define MUSIC_WORDS ".mp3, .m4a, .flac, .ogg, .opus, .wav and more. The pack gets its own copy, as .ogg."
#endif
typedef struct { char file[72], title[S3_TEXT(55)]; int secs, loud; } music_song; /* (secs: how long it plays, 0 not known; loud: in dB over or under how it is, up to MUSIC_LOUD) */
#define MUSIC_LOUD 10
typedef struct {
  char id[56]; /* its folder's name */
  s3_info info;
  char cover[24];
  int n;
  music_song *song; /* MUSIC_SONGS of them */
  char *path[MUSIC_SONGS]; /* the songs' files, for the player (bgm_play); good until the packs are read again */
  uint32_t tex; int tex_tried;
} music_pack;

#ifdef FURA_LITE /* (Lite has no mods) */
static inline void music_scan(void) {}
static inline int music_packs(void) { return 0; }
static inline music_pack *music_at(int i) { (void)i; return NULL; }
static inline int music_find(const char *id) { (void)id; return -1; }
static inline int music_key(const char *id) { (void)id; return 0; }
static inline const char *music_key_id(int key) { (void)key; return ""; }
static inline music_pack *music_by_key(int key) { (void)key; return NULL; }
static inline int music_convert(char *said, size_t n) { (void)said, (void)n; return 0; }
static inline float music_gain(void) { return 1.0f; }
static inline uint32_t music_cover(int i) { (void)i; return 0; }
#else
void music_scan(void); /* mods/music read again */
int music_packs(void);
music_pack *music_at(int i);
int music_find(const char *id); /* its place, -1 when it is not here */
/* a pack's id as a number that stays (0 none), for a car's choice in memory; and back */
int music_key(const char *id);
const char *music_key_id(int key);
music_pack *music_by_key(int key); /* NULL: none, not here, or no song in it */

const char *music_dir(int i); /* its folder */
int music_new(const char *name); /* an empty one: its place, -1 */
int music_save(int i);           /* its manifest written: 0 */
/* a song for it: 0 it is in, 1 it is made an .ogg first (music_convert), -1 and why */
int music_add(int i, const char *path, char *why, size_t n);
/* each frame: the songs being made .ogg. 1 one is in its pack now, -1 it did not work, and what to say of it; else 0 */
int music_convert(char *said, size_t n);
/* how many songs are still being made .ogg for pack i (-1: for any); of the nth its title, and how far it is, 0 to 1 (nth -1: only how many) */
int music_waiting(int i, int nth, const char **title, float *part);
float music_gain(void); /* what the player's level is times for the song playing now: its loudness; 1 for the arcade's */
void music_remove(int i, int song);
void music_delete(int i);
int music_set_cover(int i, const void *bytes, size_t n); /* a PNG or JPEG, made MUSIC_COVER pixels a side */
#define MUSIC_COVER 256
uint32_t music_cover(int i); /* its cover's texture, 0 none */
int music_export(int i, const char *to, char *why, size_t n); /* (without the loudness: that is this player's) */
#endif

#endif
