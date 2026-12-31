// N3096 6.2.3, 6.5.3.4 and 6.6. Tag lookup is independent of ordinary names.
#include "api.h"
typedef char Strip;
static_assert(alignof(struct Strip) == alignof(int));
static_assert(alignof(Band) < sizeof(struct Strip));
static_assert(alignof(union Overlay) == alignof(long long));
static_assert(_Alignof(Data) < sizeof(Data));
