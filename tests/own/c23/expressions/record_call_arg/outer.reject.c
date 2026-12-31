// N3096 6.5.2.2p2. The outer call requires a second argument.
#include "api.h"
int bad(int n) {
    return consume_pair(make_pair(n));
}
//! error[ycxx]@4:37
//! error[gcc]@4:12
//! error[clang]@4:37
