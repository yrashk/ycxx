// N3096 6.2.1 and 6.5.2.2. The hidden inner function is not callable.
enum Delta : short { Down = -9 };
enum Delta relay(enum Delta);
int observe(enum Delta);
int test(int relay) { return observe(relay(Down)); }
//! error[ycxx]@5:38
//! error[gcc]@5:38
//! error[clang]@5:43
