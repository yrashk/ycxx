// [expr.ref], [expr.sub], [expr.assign]
#include "table.h"

void change(const Table &t) {
    t.weights[1] = 7; //! error
}
