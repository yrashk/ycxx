// N3096 6.5.2.2p1-2. The integer member is not a function pointer.
#include "table.h"
int wrong(const Table *table) {
    return table->value(1);
}
//! error[gcc]@4:12
//! error[clang]@4:24
//! error[ycxx]@4:19
