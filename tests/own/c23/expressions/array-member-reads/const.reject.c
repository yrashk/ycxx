// N3096 6.5.2.3p4 and 6.5.16p2. The element inherits const from the table.
#include "table.h"

void change(const struct Table *t) {
    t->weights[1] = 7; //! error
}
