// [expr.call]. The inner function has no default argument.
enum Delta : short { Down = -9 };
Delta relay(Delta);
int observe(Delta);
int test() { return observe(relay()); } //! error
