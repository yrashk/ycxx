// N3096 6.6 and 6.7.10. The selected file-scope value must be constant.
#include "api.h"
int source = 97;
union Pair bad = {.right = source};
//! error@4:28
