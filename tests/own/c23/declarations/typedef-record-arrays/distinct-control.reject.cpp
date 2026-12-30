// [dcl.typedef] and [expr.call]. Decay preserves the unrelated element type.
#include "api.h"
int visit(Entry *);
int bad() {
    Bin rows[] = {{7, 11}};
    return visit(rows); //! error
}
