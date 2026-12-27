/* A song in any common kind of file as an .ogg, the kind the player plays (platform/sdl2/bgm.c), for the music packs (music.c). What reads it is the device's own: ffmpeg on
 * a PC (the setup needs it too), Android's decoders on a phone, where libvorbis writes it (platform/android/build_apk.py gets it). A few at once, each on a
 * thread of its own. */
#ifndef TOOGG_H
#define TOOGG_H

enum { TOOGG_DONE, TOOGG_BUSY, TOOGG_BAD /* not a song it can read */, TOOGG_NONE /* nothing here to do it with */ };

#define TOOGG_SECS (15 * 60) /* what is past this is left out: the player holds a song in memory whole, 10 MB a minute */

#define TOOGG_JOBS 4
/* from into to (written whole or not at all): its job, or -1 while as many are being made as this device should (half its cores: the game goes on) */
int toogg_start(const char *from, const char *to);
/* what became of it: TOOGG_BUSY until it is through; how far it is, 0 to 1; and its place given back, once it is through */
int toogg_state(int job);
float toogg_part(int job);
void toogg_free(int job);

#endif
