// [conv.qual], [expr.ref] and [expr.assign]. The member is const through this view.
#include "api.h"
void bad() {
    Entry rows[2] = {{5, 7}};
    const struct Slot *view = rows;
    view->count = 41; //! error
}
