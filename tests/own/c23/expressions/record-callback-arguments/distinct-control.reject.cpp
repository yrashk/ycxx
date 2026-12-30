// [expr.call] and [dcl.init]. The unrelated class cannot initialize the parameter.
#include "api.h"
struct Other { int lane[6]; };
int bad(Visit visit, Other value) {
    return visit(value, 0, 1); //! error
}
