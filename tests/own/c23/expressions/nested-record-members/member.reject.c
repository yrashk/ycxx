// N3096 6.7.10. The outer name is not a member of the selected child.
#include "api.h"
struct Box bad = {.p.buf = 17};
//! error@3:22
