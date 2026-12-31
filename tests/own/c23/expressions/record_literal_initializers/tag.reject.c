// N3096 6.7.10. The second initializer has a different structure type.
#include "api.h"
struct Other { int x; int y; };
void bad(int n) {
    struct Point a = (struct Point){n, 2}, b = (struct Other){3, 4};
}
//! error[ycxx]@5:48
//! error[gcc]@5:48
//! error[clang]@5:44
