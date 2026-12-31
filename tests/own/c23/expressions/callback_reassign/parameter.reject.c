// N3096 6.5.16p2 and 6.7.6.3. The parameter object retains top-level const.
#include "api.h"
void bad(Action const fn) {
    fn = nullptr;
}
//! error[ycxx]@4:5
//! error[gcc]@4:8
//! error[clang]@4:8
