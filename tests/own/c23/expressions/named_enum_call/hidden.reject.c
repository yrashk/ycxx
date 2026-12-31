// N3096 6.2.1 and 6.5.2.2p1. The parameter hides the enum-returning function.
#include "api.h"
enum Outcome bad(int classify) {
    return classify(7);
}
//! error[ycxx]@4:12
//! error[gcc]@4:12
//! error[clang]@4:20
