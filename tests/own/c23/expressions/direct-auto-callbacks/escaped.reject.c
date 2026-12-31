// N3096 6.2.1. The second call is outside the pointer's scope.
#include "api.h"
int bad(int n) {
    {
        int (*op)(int) = increment;
        n = op(n);
    }
    return op(n);
}
//! error@8:12
