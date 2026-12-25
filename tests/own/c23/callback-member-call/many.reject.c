// N3096 6.5.2.2p1-2. The second argument exceeds the fixed parameter list.
#include "table.h"
int wrong(const Table *table) {
    return table->callback(1, 2);
}
//! error[gcc]@4:12
//! error[clang]@4:31
//! error[ycxx]@4:31
