// N3096 6.5.2.3 and 6.5.3.2. Both paths preserve the receiver's qualification.
#include "view.h"
const int *first(const struct View *p) { return &p->i; }
const long *wide(const struct View *p) { return &p->w.k; }
