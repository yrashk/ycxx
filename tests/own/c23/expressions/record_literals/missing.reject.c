// N3096 6.5.2.3. The selected member must belong to the literal's type.
#include "api.h"
int bad(void) {
    return (struct Pair){}.middle;
}
//! error[ycxx]@4:28
//! error[gcc]@4:27
//! error[clang]@4:28
