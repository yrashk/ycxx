// [expr.ass]. The local callback pointer is const.
extern "C" {
#include "api.h"
void bad(Action fn) {
    Action const current = fn;
    current = adjust; //! error
}
}
