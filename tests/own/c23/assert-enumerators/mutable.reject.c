// N3096 6.6p7-8 and 6.7.11. The selected operand reads a mutable object.
enum { Limit = 5 };
int amount = 5;
static_assert(amount == Limit);
//! error[gcc]@4:22
//! error[clang]@4:15
//! error[ycxx]@4:15
