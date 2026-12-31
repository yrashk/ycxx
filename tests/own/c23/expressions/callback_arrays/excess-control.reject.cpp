// [dcl.init.aggr]. The array has room for one callback.
extern "C" {
#include "api.h"
int bad(int n) {
    Action steps[1] = {raise_by_five, lower_by_nine}; //! error
    return steps[0](n);
}
}
