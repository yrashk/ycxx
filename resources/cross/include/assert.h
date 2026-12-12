/* Clean-room ISO C23 <assert.h> (#3680). */
#include <ycxx_abi/target_abi.h>

#undef assert
#ifdef NDEBUG
#  define assert(_expr) ((void)0)
#else
__YCXX_EXTERN_C_BEGIN
void abort(void);
__YCXX_EXTERN_C_END
#  define assert(_expr) ((_expr) ? (void)0 : abort())
#endif
