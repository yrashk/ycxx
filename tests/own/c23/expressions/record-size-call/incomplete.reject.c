// N3096 6.5.3.4p1. The pointed-to function's argument needs the complete type here.
#include "dispatch.h"
typedef struct Later Pending;
int premature(const struct Dispatch *table) {
    return table->visit(table->context, sizeof(Pending), 7UL);
}
struct Later { int key; };
//! error[ycxx]@5:48
//! error[gcc]@5:48
//! error[clang]@5:41
