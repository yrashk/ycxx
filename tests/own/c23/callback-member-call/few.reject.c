// N3096 6.5.2.2p1-2. The callback requires one argument.
#include "table.h"
int wrong(const Table *table) {
    return table->callback();
}
//! error[gcc]@4:12
//! error[clang]@4:28
//! error[ycxx]@4:28
