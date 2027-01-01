// [expr.unary.op]. Casting an existing object to int&& yields an xvalue.
int n;
void bad() { int *p = &static_cast<int&&>(n); } //! error
