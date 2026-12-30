// N3096 6.5.2.2 and 6.5.16.1. A pointer cannot supply the signed long long argument.
#include "api.h"
long long bad(Visit visit, struct Block block, int *seed) {
    return visit(block, 0, seed); //! error:28
}
