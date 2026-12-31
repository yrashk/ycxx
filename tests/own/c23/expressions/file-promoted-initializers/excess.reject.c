// N3096 6.7.10. Only the outer tail follows the promoted high member.
// FLAGS: -pedantic-errors
#include "records.h"
struct Range bad = {.high = 71, 73, 79};
//! error@4:37
