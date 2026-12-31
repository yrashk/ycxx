// N3096 6.6, 6.7.10. The nested value requires a constant initializer.
#include "api.h"
extern int variable;
struct Box bad = {.p.b = variable};
//! error@4:26
