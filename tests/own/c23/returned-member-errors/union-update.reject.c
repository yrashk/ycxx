// N3096 6.5.2.3p7, 6.5.3.2 and 6.5.16.
union Value { int x; int y; };
union Value f(void);
void bad(void) { f().x += 3; }
//! error@4:24
