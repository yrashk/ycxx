// N3096 6.2.1 and 6.5.2.2. The parameter hides the provider.
#include "api.h"
int test(int x, int check) {
    while (check(x, Poll) == Ready) {
        x = x - 1;
    }
    return finish(x);
}
//! error[ycxx]@4:12
//! error[gcc]@4:12
//! error[clang]@4:17
