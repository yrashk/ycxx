/* Clean-room ISO C23 <ctype.h> (#3680). */
#ifndef __YCXX_CROSS_CTYPE_H
#define __YCXX_CROSS_CTYPE_H

#include <ycxx_abi/target_abi.h>

__YCXX_EXTERN_C_BEGIN

int isalnum(int);
int isalpha(int);
int isblank(int);
int iscntrl(int);
int isdigit(int);
int isgraph(int);
int islower(int);
int isprint(int);
int ispunct(int);
int isspace(int);
int isupper(int);
int isxdigit(int);
int tolower(int);
int toupper(int);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_CTYPE_H */
