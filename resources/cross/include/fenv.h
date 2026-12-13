/* Clean-room ISO C23 <fenv.h> (#3680). */
#ifndef __YCXX_CROSS_FENV_H
#define __YCXX_CROSS_FENV_H

#include <ycxx_abi/target_abi.h>

typedef unsigned int fexcept_t;
typedef struct {
  unsigned long __state[4];
} fenv_t;

#define FE_INVALID 0x01
#define FE_DIVBYZERO 0x04
#define FE_OVERFLOW 0x08
#define FE_UNDERFLOW 0x10
#define FE_INEXACT 0x20
#define FE_ALL_EXCEPT (FE_INVALID | FE_DIVBYZERO | FE_OVERFLOW | FE_UNDERFLOW | FE_INEXACT)

#define FE_TONEAREST 0
#define FE_DOWNWARD 0x400
#define FE_UPWARD 0x800
#define FE_TOWARDZERO 0xc00

__YCXX_EXTERN_C_BEGIN

int feclearexcept(int);
int fegetexceptflag(fexcept_t*, int);
int feraiseexcept(int);
int fesetexceptflag(const fexcept_t*, int);
int fetestexcept(int);
int fegetround(void);
int fesetround(int);
int fegetenv(fenv_t*);
int feholdexcept(fenv_t*);
int fesetenv(const fenv_t*);
int feupdateenv(const fenv_t*);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_FENV_H */
