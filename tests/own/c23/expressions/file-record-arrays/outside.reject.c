// N3096 6.7.10. A typedef does not change the range of row indices.
#include "pair.h"
Pair rows[2] = {[2].x = 7};
//! error@3:18
