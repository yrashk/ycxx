// [expr.ass]. The source requires two arguments.
#include "api.h"
struct Pair { int (*target)(int, int); };
void bad(Receiver *dst, const Pair *src) {
    dst->target = src->target; //! error
}
