/* force-included in every file: what the PSP's newlib lacks */
#ifndef __ASSEMBLER__
#include <sys/types.h>
#define pread psp_pread
ssize_t psp_pread(int fd, void *p, size_t n, off_t at);
/* its FPU has no doubles: a physics step's 800 roots and 270 sines took most of its time. In single precision they are the FPU's or a tenth of the work */
#include <math.h>
#define sqrt(x) sqrtf(x)
#define sin(x) sinf(x)
#define cos(x) cosf(x)
#define tan(x) tanf(x)
#define asin(x) asinf(x)
#define acos(x) acosf(x)
#define atan(x) atanf(x)
#define atan2(y, x) atan2f(y, x)
#endif
