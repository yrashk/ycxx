// [expr.ref], [expr.unary.op] and [expr.assign].
struct Value { int x; int y; };
struct Value f(void);
int *bad(void) { return &f().x; } //! error
