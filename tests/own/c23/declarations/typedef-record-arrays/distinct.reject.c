// N3096 6.2.7 and 6.5.2.2. Equal members do not make the pointer types compatible.
#include "api.h"
int visit(Entry *);
int bad(void) {
    Bin rows[] = {{7, 11}};
    return visit(rows); //! error:18
}
