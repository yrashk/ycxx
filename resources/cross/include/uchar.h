/* Clean-room ISO C23 <uchar.h> (#3680). */
#ifndef __YCXX_CROSS_UCHAR_H
#define __YCXX_CROSS_UCHAR_H

#include <stddef.h>
#include <wchar.h>
#include <ycxx_abi/target_abi.h>

#ifndef __cplusplus
typedef unsigned char char8_t;
typedef __UINT16_TYPE__ char16_t;
typedef __UINT32_TYPE__ char32_t;
#endif

__YCXX_EXTERN_C_BEGIN

size_t mbrtoc8(char8_t*, const char*, size_t, mbstate_t*);
size_t c8rtomb(char*, char8_t, mbstate_t*);
size_t mbrtoc16(char16_t*, const char*, size_t, mbstate_t*);
size_t c16rtomb(char*, char16_t, mbstate_t*);
size_t mbrtoc32(char32_t*, const char*, size_t, mbstate_t*);
size_t c32rtomb(char*, char32_t, mbstate_t*);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_UCHAR_H */
