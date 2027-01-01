// [expr.ref] and [expr.unary.op]. A non-reference union member is also an xvalue.
union Choice { int x; int y; };
Choice source();
void bad() { int *p = &source().x; } //! error
