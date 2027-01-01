// [expr.ref], [expr.unary.op] and [expr.assign].
union Value { int x; int y; };
union Value f(void);
void bad(void) { f().x += 3; } //! error
