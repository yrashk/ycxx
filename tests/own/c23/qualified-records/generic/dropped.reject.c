// N3096 6.5.2.3p3. The record adds volatile to the const field.
struct Gauge { const int limit; };
extern volatile struct Gauge changing;
static_assert(_Generic(&changing.limit, const int *: 1, default: 0));
//! error[ycxx]@4:15
//! error[gcc]@4:1
//! error[clang]@4:15
