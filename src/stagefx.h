/* The stage's moving scenery (the arcade's clStageEffectObjectManager / clStageTraceObjectManager): the planes, airships, helicopters,
 * monorails, the Yurikamome, the Nagoya trains, the tanker and the water bus that go by along their routes as the player reaches the
 * stretches of road the arcade's trigger table names. The tables and routes are src/stagefxdb.h, the models data/stagefx/<name>.wpk
 * (tools/stage/pack_stagefx.py). */
#ifndef STAGEFX_H
#define STAGEFX_H

#include "render.h"

/* the models, from data_dir/stagefx (once; a missing one is left out) */
void stagefx_init(const char *data_dir);
/* a race begins: nothing shown, every trigger ready again; night picks the models' night versions */
void stagefx_start(int night, int nagoya);
/* one arcade frame (60 a second): running (play state 2, the race on) lets the player's place (area, odometer in mm: CSeq::GetInfoMyCarPlace)
 * wake what its stretch of road has; what is awake moves on (car: the player's position, for the fireworks' loudness) */
void stagefx_step(int running, int area, float odo_mm, const float car[3]);
/* how many there can be, and object i's model and matrix as drawn now (t: how far past the last step, 0..1, smooth motion's blend; 1 the
 * step's own): 0 when it is not shown (the moving ones, then clTrain's standing train) */
int stagefx_count(void);
int stagefx_shown(int i, float t, float m[16], const wpk_scene **model);
/* an oncoming car's headlight (side 0 left, 1 right) of traffic model `model` (CAR_TRAFFIC_*) at its car's matrix, `size` its
 * car_traffic.lamp: the model to draw and its matrix in m, NULL none */
const wpk_scene *stagefx_lamp(int model, int side, const float body[16], float size, float m[16]);
/* the fireworks (clFireWorkManager), camera facing, added onto the scene (view: the race camera's; t as above) */
void stagefx_draw_fireworks(const mat4 *proj, const mat4 *view, float t, render_params *rp);
/* the factory smoke, the cherry petals and Nagoya's billboard (blended, after the scene) */
void stagefx_draw_world(const mat4 *proj, const mat4 *view, render_params *rp);
/* the shooting stars and the birds: the arcade's sky view's (mask 1; proj its far plane, 600000), after the sky box */
void stagefx_draw_sky(const mat4 *proj, const mat4 *view, float t, render_params *rp);
/* the birds (clBirdManager), the same way */
void stagefx_draw_birds(const mat4 *proj, const mat4 *view, float t, render_params *rp);
/* the player's speed (km/h) this step (vel: SInfoCarEffect's velocity's length, the cherry petals'), and the Time Attack's course (getTaCourseSelect; -1 not a Time Attack): the speed cameras', the
 * shooting stars' and the Hakone birds' speeds */
void stagefx_player(float kmh, int ta_course, float vel);
/* 1 once after a speed camera flashed (clOrvis::awake: the HUD plays its flash) */
int stagefx_orvis_fired(void);

#endif
