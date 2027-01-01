// [expr.ref] and [expr.unary.op]. The non-reference member follows the base's category.
struct Box { int x; };
Box source();
void bad() { int *p = &source().x; } //! error
