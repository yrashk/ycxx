// [expr.call] and [expr.unary.op]. The call expression is an xvalue.
int&& source();
void bad() { int *p = &source(); } //! error
