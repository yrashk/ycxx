// [conv.func] and [expr.call]. A two-argument function cannot supply a Transform.
extern "C" {
#include "api.h"
int pair(int x, int y);
}
int bad() {
    return invoke(pair, 2); //! error
}
