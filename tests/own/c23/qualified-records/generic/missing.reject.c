// N3096 6.5.2.3p1. The member must belong to the union.
union Port { int data; };
extern volatile union Port input;
static_assert(_Generic(&input.signal, default: 1));
//! error[ycxx]@4:31
//! error[gcc]@4:30
//! error[gcc]@4:15
//! error[clang]@4:31
