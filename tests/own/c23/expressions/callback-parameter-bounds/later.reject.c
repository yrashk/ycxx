// N3096 6.2.1. A later local constant is not visible in the bound.
#include "api.h"
int bad(void) {
    int (*op)(int a[Later]) = nullptr;
    enum { Later = 2 };
    return 0;
}
//! error@4:21
