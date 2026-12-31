// N3096 6.7.10 and 6.5.16p2. Initialization is valid but reassignment is forbidden.
#include "api.h"
int bad(int input) {
    const Reply response = fetch(input);
    response = Complete;
    return 0;
}
//! error[ycxx]@5:5
//! error[gcc]@5:14
//! error[clang]@5:14
