// N3096 6.2.7, 6.5.16.1 and 6.7.10p12. Equal layouts do not make these types compatible.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void) {
    Bin rows[] = {{17, 19}};
    Entry *view = rows; //! error
    return view->count;
}
