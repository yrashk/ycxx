// [expr.ref], [expr.unary.op] and [expr.assign].
struct Value { int x; int y; };
struct Value f(void);
void bad(void) { f().x += 3; } //! error
