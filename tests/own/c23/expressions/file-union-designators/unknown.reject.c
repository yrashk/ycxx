// N3096 6.7.10. An early designator must name a member even when superseded.
#include "api.h"
union Pair bad = {.missing = 83, .right = 89};
//! error@3:20
