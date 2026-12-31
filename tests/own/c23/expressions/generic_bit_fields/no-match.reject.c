// N3096 6.5.1.1. Unary plus promotes the field to int on all profiles.
#include "fields.h"
int bad(struct Widths *p) {
    return _Generic(+p->u8, unsigned int: 1); //! error@+0:21
}
