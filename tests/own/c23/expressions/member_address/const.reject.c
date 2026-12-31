// N3096 6.5.2.3p3–4 and 6.5.16.1. Const propagates through the nested member.
#include "api.h"
void write_value(int *);
void bad(const struct Panel *p) {
    write_value(&p->inner.value); //! error:17
}
