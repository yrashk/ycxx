// N3096 6.5.2.3 and 6.5.16. The view is valid, but its member is const.
#include "api.h"
void bad(void) {
    Entry rows[2] = {{5, 7}};
    const struct Slot *view = rows;
    view->count = 41; //! error
}
