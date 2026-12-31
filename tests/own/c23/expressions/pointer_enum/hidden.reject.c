// N3096 6.2.1 and 6.3.2.3p3. A parameter cannot be an integer constant expression.
#include "api.h"
void bad(int Absent) {
    unsigned char *selected = Absent;
}
//! error[ycxx]@4:31
//! error[gcc]@4:31
//! error[clang]@4:20
