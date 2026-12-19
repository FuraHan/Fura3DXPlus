/* Photo and video capture for the Free Cam (v1.3.2, Full edition only): the frame as drawn, without the Free Cam's controls, saved under
 * <save>/captures/photos (PNG) and <save>/captures/videos (an MP4 through ffmpeg on a desktop that has it, else a folder of PNG frames).
 * Switch and Android: photos only (also put in the system gallery by platform_gallery_photo; recording is PC only). docs/features/CAMERA_MODES.md §5. */
#ifndef CAPTURE_H
#define CAPTURE_H

#ifdef FURA_LITE
static inline const char *capture_service(const char *save_dir, int w, int h, float dt, int photo, int rec_toggle) { (void)save_dir; (void)w; (void)h; (void)dt; (void)photo; (void)rec_toggle; return 0; }
static inline void capture_stop(void) {}
static inline int capture_recording(float *secs) { (void)secs; return 0; }
#else
/* Once a frame, with the scene drawn and the controls not yet (the bound framebuffer, w x h): takes a photo, starts or stops the recording when asked,
 * and writes a recording's frame. Returns a one-line notice or NULL. */
const char *capture_service(const char *save_dir, int w, int h, float dt, int photo, int rec_toggle);
/* Ends a recording (leaving the Free Cam) */
void capture_stop(void);
/* 1 while recording, and for how many seconds */
int capture_recording(float *secs);
#endif

#endif
