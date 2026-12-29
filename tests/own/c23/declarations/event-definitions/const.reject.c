// N3220 6.5.3.4 and 6.5.17.1. Top-level const still applies to the parameter object.
#include "api.h"
int push(struct Event *original, const Entry item) {
    item.change = 1;
    return original->time;
}
//! error[ycxx]@4:10
//! error[gcc]@4:17
//! error[clang]@4:17
