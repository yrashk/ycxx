// N3096 6.2.7 and 6.5.2.2. Equal lane counts do not make the tags compatible.
#include "api.h"
struct Other { int lane[6]; };
int bad(Visit visit, struct Other value) {
    return visit(value, 0, 1); //! error:18
}
