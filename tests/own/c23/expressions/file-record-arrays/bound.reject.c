// N3096 6.7.6.2 and 6.2.7. Two explicit constant bounds for the same array must agree.
#include "pair.h"
extern struct P rows[2];
Pair rows[3];
//! error@4:6
