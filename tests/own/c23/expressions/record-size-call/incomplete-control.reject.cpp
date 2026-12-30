// [expr.sizeof]. The class is incomplete when the argument is formed.
#include "dispatch.h"
struct Later;
using Pending = Later;
int premature(const Dispatch *table) {
    return table->visit(table->context, sizeof(Pending), 7UL); //! error
}
struct Later { int key; };
