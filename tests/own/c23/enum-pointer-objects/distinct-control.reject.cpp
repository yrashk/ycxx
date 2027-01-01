// [dcl.enum], [basic.link] and [basic.start.static].
enum A : int { First };
enum B : int { Second };
enum A item, *p;
enum B other;
void bad(void) { p = &other; } //! error
