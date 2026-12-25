// [expr.call]. The integer field cannot be called.
#include "table.h"
int wrong(const Table *table) {
    return table->value(1); //! error
}
