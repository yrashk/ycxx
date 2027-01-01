// [expr.ref] and [expr.unary.op]. No temporary is needed to make the member an xvalue.
struct Box { int x; };
Box box;
void bad() { int *p = &static_cast<Box&&>(box).x; } //! error
