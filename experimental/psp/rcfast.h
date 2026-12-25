/* rcfast.h: memory for the code of rcfast.py. The arcade's memory is one array at a fixed place, so its stack (S: esp, and ebp as a frame) and its
 * constant places (C) are one instruction away. A pointer (G) is looked at once: inside, and even, or it goes the long way round, which knows
 * the null page, odd places and bad addresses as before. A small distance from a good pointer can end in RC_PAD at most. */
#ifndef RCFAST_H
#define RCFAST_H
#define RC_PAD 0x8000
extern uint8_t rc_arena[RC_PAD + RC_MEM_SIZE + RC_PAD];
#define rc_likely(x) __builtin_expect(!!(x), 1)
/* a function's first line: where the arcade's address 0 would be, in a register and unknown to the compiler, so that it adds a pointer to it once
 * and leaves the small distance to the load itself */
#define RC_HERE uint8_t *H_ = rc_arena + RC_PAD - RC_MEM_BASE; __asm__("" : "+r"(H_));
#define rc_at(b, o) ((void *)(H_ + (uint32_t)(b) + (o)))
#define rc_fixed(o) ((void *)(rc_arena + RC_PAD + ((o) - RC_MEM_BASE)))
uint32_t rc_far8(uint32_t a) __attribute__((cold, noinline, pure));
uint32_t rc_far16(uint32_t a) __attribute__((cold, noinline, pure));
uint32_t rc_far32(uint32_t a) __attribute__((cold, noinline, pure));
void rc_away8(uint32_t a, uint32_t v) __attribute__((cold, noinline));
void rc_away16(uint32_t a, uint32_t v) __attribute__((cold, noinline));
void rc_away32(uint32_t a, uint32_t v) __attribute__((cold, noinline));
RC_INLINE uint32_t f2u(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
RC_INLINE float u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
RC_INLINE uint32_t ror2(uint32_t v) { return v >> 2 | v << 30; }
#define RC_IN(b) rc_likely((uint32_t)((b) - RC_MEM_BASE) < RC_MEM_SIZE)
#define RC_IN4(b, o) (!((o) & 3) && rc_likely(ror2((uint32_t)((b) - RC_MEM_BASE)) < RC_MEM_SIZE / 4))

/* a place that is good: its distance says whether it is even */
#define RC_GET(T, b, o) ({ T v_; if ((o) & (sizeof(T) - 1)) memcpy(&v_, rc_at(b, o), sizeof v_); else v_ = *(const T *)rc_at(b, o); v_; })
#define RC_PUT(T, b, o, v) do { const T v_ = (T)(v); if ((o) & (sizeof(T) - 1)) memcpy(rc_at(b, o), &v_, sizeof v_); else *(T *)rc_at(b, o) = v_; } while (0)
#define M8S(b, o) ((uint32_t)RC_GET(uint8_t, b, o))
#define M16S(b, o) ((uint32_t)RC_GET(uint16_t, b, o))
#define M32S(b, o) RC_GET(uint32_t, b, o)
#define MFS(b, o) RC_GET(float, b, o)
#define W8S(b, o, v) RC_PUT(uint8_t, b, o, v)
#define W16S(b, o, v) RC_PUT(uint16_t, b, o, v)
#define W32S(b, o, v) RC_PUT(uint32_t, b, o, v)
#define WFS(b, o, v) RC_PUT(float, b, o, v)

#define RC_CONST(o) ((uint32_t)((uint32_t)(o) - RC_MEM_BASE) < RC_MEM_SIZE - 4)
#define M8C(z, o) (RC_CONST(o) ? RC_CGET(uint8_t, o) : M8(o##u))
#define M16C(z, o) (RC_CONST(o) ? RC_CGET(uint16_t, o) : M16(o##u))
#define M32C(z, o) (RC_CONST(o) ? RC_CGET(uint32_t, o) : M32(o##u))
#define MFC(z, o) (RC_CONST(o) ? RC_CGET(float, o) : MF(o##u))
#define RC_CGET(T, o) ({ T c_; if ((o##u) & (sizeof(T) - 1)) memcpy(&c_, rc_fixed(o##u), sizeof c_); else c_ = *(const T *)rc_fixed(o##u); c_; })
#define RC_CPUT(T, o, v) do { const T c_ = (T)(v); if ((o##u) & (sizeof(T) - 1)) memcpy(rc_fixed(o##u), &c_, sizeof c_); else *(T *)rc_fixed(o##u) = c_; } while (0)
#define W8C(z, o, v) do { if (RC_CONST(o)) RC_CPUT(uint8_t, o, v); else W8(o##u, v); } while (0)
#define W16C(z, o, v) do { if (RC_CONST(o)) RC_CPUT(uint16_t, o, v); else W16(o##u, v); } while (0)
#define W32C(z, o, v) do { if (RC_CONST(o)) RC_CPUT(uint32_t, o, v); else W32(o##u, v); } while (0)
#define WFC(z, o, v) do { if (RC_CONST(o)) RC_CPUT(float, o, v); else WF(o##u, v); } while (0)

RC_INLINE uint32_t m8g_(uint8_t *H_, uint32_t b, int32_t o) { return RC_IN(b) ? *(const uint8_t *)rc_at(b, o) : rc_far8(b + (uint32_t)o); }
#define M8G(b, o) m8g_(H_, b, o)
RC_INLINE uint32_t m16g_(uint8_t *H_, uint32_t b, int32_t o) { return !(o & 1) && RC_IN(b) && !(b & 1) ? *(const uint16_t *)rc_at(b, o) : rc_far16(b + (uint32_t)o); }
#define M16G(b, o) m16g_(H_, b, o)
RC_INLINE uint32_t m32g_(uint8_t *H_, uint32_t b, int32_t o) { return RC_IN4(b, o) ? *(const uint32_t *)rc_at(b, o) : rc_far32(b + (uint32_t)o); }
#define M32G(b, o) m32g_(H_, b, o)
RC_INLINE float mfg_(uint8_t *H_, uint32_t b, int32_t o) { return RC_IN4(b, o) ? *(const float *)rc_at(b, o) : u2f(rc_far32(b + (uint32_t)o)); }
#define MFG(b, o) mfg_(H_, b, o)
RC_INLINE void w8g_(uint8_t *H_, uint32_t b, int32_t o, uint32_t v) { if (RC_IN(b)) *(uint8_t *)rc_at(b, o) = (uint8_t)v; else rc_away8(b + (uint32_t)o, v); }
#define W8G(b, o, v) w8g_(H_, b, o, v)
RC_INLINE void w16g_(uint8_t *H_, uint32_t b, int32_t o, uint32_t v) { if (!(o & 1) && RC_IN(b) && !(b & 1)) *(uint16_t *)rc_at(b, o) = (uint16_t)v; else rc_away16(b + (uint32_t)o, v); }
#define W16G(b, o, v) w16g_(H_, b, o, v)
RC_INLINE void w32g_(uint8_t *H_, uint32_t b, int32_t o, uint32_t v) { if (RC_IN4(b, o)) *(uint32_t *)rc_at(b, o) = v; else rc_away32(b + (uint32_t)o, v); }
#define W32G(b, o, v) w32g_(H_, b, o, v)
RC_INLINE void wfg_(uint8_t *H_, uint32_t b, int32_t o, float v) { if (RC_IN4(b, o)) *(float *)rc_at(b, o) = v; else rc_away32(b + (uint32_t)o, f2u(v)); }
#define WFG(b, o, v) wfg_(H_, b, o, v)
#endif
