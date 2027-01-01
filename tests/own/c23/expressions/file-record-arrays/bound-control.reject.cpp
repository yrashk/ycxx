// [dcl.array] and [basic.link]. A different constant bound changes the array type.
#include "pair.h"
extern struct P rows[2];
Pair rows[3]; //! error
