// N3096 6.5.2.2p1-2. A pointer cannot implicitly supply the integer parameter.
#include "table.h"
int wrong(const Table *table) {
    return table->callback(table);
}
//! error[gcc]@4:28
//! error[clang]@4:28
//! error[ycxx]@4:28
