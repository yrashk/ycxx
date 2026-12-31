// N3096 6.5.4p2. The operand of this cast must be scalar.
#include "api.h"
struct Message { int code; };
void bad(struct Message message) {
    send((Action)message);
}
//! error[ycxx]@5:18
//! error[gcc]@5:5
//! error[clang]@5:18
