// N3096 6.5.2.2. The outer argument count is correct.
enum Delta : short { Down = -9 };
enum Delta relay(enum Delta);
int observe(enum Delta);
int test(void) { return observe(relay()); }
//! error[ycxx]@5:39
//! error[gcc]@5:33
//! error[clang]@5:39
