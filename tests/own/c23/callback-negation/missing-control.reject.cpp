// [expr.ref] and [expr.unary.op]. The operand names a missing member.
#include "records.h"
int unavailable(const ReviewTable *table) {
    if (!table->third) return 1; //! error
    return 0;
}
