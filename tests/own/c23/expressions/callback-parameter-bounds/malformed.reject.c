// N3096 6.7.6.2. Adjustment cannot discard an incomplete expression.
#include "api.h"
int bad(void) {
    int (*op)(int a[2 + ]) = nullptr;
    return 0;
}
//! error@4:25
