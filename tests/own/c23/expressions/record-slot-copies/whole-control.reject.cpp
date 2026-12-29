// [expr.ass]. Arrays cannot be assigned as a whole.
#include "box.h"
int bad(Box *box, const Box *src) {
    box->slots = src->slots; //! error
    return 0;
}
