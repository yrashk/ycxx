// N3096 6.5.3.2p3 and 6.5.16.1. The selected object has type unsigned short.
#include "api.h"
void write_value(int *);
void bad(struct Panel *p) {
    write_value(&p->code); //! error:17
}
