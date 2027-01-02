// N3096 6.7.3p11. The second declaration loses volatile.
#include "types.h"
const volatile Choice shared;
extern const union Sample shared;
//! error@4:27
