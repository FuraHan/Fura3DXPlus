/* Custom maps' native physics (EXPERIMENTAL): the arcade's own CMachine driven on a .F3DLC map's WCL2 collision mesh.
 * The machine lives at the map's own coordinates (millimetres: 100 x the display units). A few recompiled functions are
 * answered here instead (rc_on_override, the list in tools/recomp/mkrcfn.py): the ground under each wheel
 * (CSlit::GetY_OfNeighbor), the walls (CHit::CourseHit), and the course's steering, side push, reverse limit and tracker
 * (CMachine::RoadDirect, RoadSidePush, CSlitAdv::LimitReverse, CSlit::Consist), which have no course to follow here.
 * docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md has the design. Not in Lite. */
#ifndef CMAPPHYS_H
#define CMAPPHYS_H

#include <stdint.h>

#include "collide.h"

#ifdef FURA_LITE
static inline int cmapphys_available(void) { return 0; }
static inline int cmapphys_active(void) { return 0; }
static inline void cmapphys_attach(uint32_t machine, const col_world *w) { (void)machine; (void)w; }
static inline void cmapphys_detach(void) {}
static inline void cmapphys_roam(uint32_t machine) { (void)machine; }
static inline int cmapphys_place(const float pos_du[3], float yaw) { (void)pos_du; (void)yaw; return 0; }
static inline int cmapphys_ground_du(float x, float z, float y_ref, float *y) { (void)x; (void)z; (void)y_ref; (void)y; return 0; }
static inline int cmapphys_on_ground(void) { return 1; }
static inline int cmapphys_surface(void) { return 0; }
static inline float cmapphys_wheel_h(int k) { (void)k; return 0.0f; }
#else
/* every function native mode needs was found in this build's phys_rc.c (src/phys/rc_fn.h) */
int cmapphys_available(void);
int cmapphys_active(void);
/* start answering for machine `machine` (yt::CMachine's address) on world w; detach stops */
void cmapphys_attach(uint32_t machine, const col_world *w);
void cmapphys_detach(void);
/* Open Roam on a stock course: machine `machine` is never held by the course's reverse limit (0 stops) */
void cmapphys_roam(uint32_t machine);
/* put the machine at rest at pos (display units, on the ground found below pos[1] + 2 m) facing yaw (the display's:
 * atan2 of the body's forward x and z); 0 when not attached */
int cmapphys_place(const float pos_du[3], float yaw);
/* the walkable ground at x, z no more than a step above y_ref (display units) */
int cmapphys_ground_du(float x, float z, float y_ref, float *y);
/* last step: any wheel on the ground; the surface (COL_SURF_*) under the car */
int cmapphys_on_ground(void);
int cmapphys_surface(void);
float cmapphys_wheel_h(int k); /* (a wheel's ground, du: for the log) */
#endif

#endif
