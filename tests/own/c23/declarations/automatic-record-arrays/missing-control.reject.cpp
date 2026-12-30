// [dcl.array]. The preceding bound applies only to the first declarator.
#include "api.h"
int bad() {
    Entry fixed[2], missing[]; //! error
    return 0;
}
