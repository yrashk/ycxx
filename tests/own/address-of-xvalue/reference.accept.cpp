// [expr.ref]. A reference member yields an lvalue even when the base is an xvalue.
struct View { int& x; };
View source();
int *read_address() { return &source().x; }
