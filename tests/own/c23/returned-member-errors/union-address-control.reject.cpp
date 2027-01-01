// [expr.ref], [expr.unary.op] and [expr.assign].
union Value { int x; int y; };
union Value f(void);
int *bad(void) { return &f().x; } //! error
