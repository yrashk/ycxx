/* Clean-room ISO C23 <setjmp.h> (#3680). */
#ifndef __YCXX_CROSS_SETJMP_H
#define __YCXX_CROSS_SETJMP_H

#include <ycxx_abi/target_abi.h>

typedef long jmp_buf[__YCXX_JMP_BUF_LONGS];

__YCXX_EXTERN_C_BEGIN

int setjmp(jmp_buf);
void longjmp(jmp_buf, int);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_SETJMP_H */
