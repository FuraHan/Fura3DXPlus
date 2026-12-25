/* rcfast_mem.c: the arcade's memory, and the long way round (rcfast.h) */
#include "rc_runtime.h"
#include "rcfast.h"
uint8_t rc_arena[RC_PAD + RC_MEM_SIZE + RC_PAD] __attribute__((aligned(64)));
uint32_t rc_far8(uint32_t a) { return M8(a); }
uint32_t rc_far16(uint32_t a) { return M16(a); }
uint32_t rc_far32(uint32_t a) { return M32(a); }
void rc_away8(uint32_t a, uint32_t v) { W8(a, v); }
void rc_away16(uint32_t a, uint32_t v) { W16(a, v); }
void rc_away32(uint32_t a, uint32_t v) { W32(a, v); }
#ifndef FURA_PSP /* (there rc_load_image does it) */
__attribute__((constructor)) static void init(void) { rc_mem = rc_arena + RC_PAD; } /* (rc_load_image makes one only where there is none) */
#endif
