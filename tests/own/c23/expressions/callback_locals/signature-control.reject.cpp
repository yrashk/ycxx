// [conv.func] and [dcl.init]. Distinct parameter lists prevent initialization.
extern "C" {
#include "api.h"
int combine(int, int);
int bad(int n) {
    Action fn = combine; //! error
    return fn(n);
}
}
