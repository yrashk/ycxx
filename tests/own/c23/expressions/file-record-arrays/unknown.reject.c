// N3096 6.7.10. The field must belong to the selected row.
#include "pair.h"
struct P rows[2] = {[1].z = 7};
//! error@3:25
