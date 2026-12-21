// WG14 N3096 6.5.2.2. Call back into the consumer with the entire record.
#ifdef __cplusplus
#error Compile this provider as C23
#endif
#include "library.h"

Score fold(struct Block block, int count, Score seed, Visitor visit) {
    for (int i = 0; i < count; ++i)
        seed = visit(block, i, seed);
    return seed;
}
