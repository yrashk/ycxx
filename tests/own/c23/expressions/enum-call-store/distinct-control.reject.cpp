// [dcl.enum] and [expr.ass]. Distinct C++ enums have no implicit assignment conversion.
#include "api.h"
enum Signal { Pause = -23, Go = 17 };
int bad(int code) {
    Signal result;
    result = sample_phase(code); //! error
    return result;
}
