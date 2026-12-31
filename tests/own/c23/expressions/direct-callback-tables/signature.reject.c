// N3096 6.5.16.1 and 6.7.10. The initializer requires a unary function.
// FLAGS: -pedantic-errors
int wrong(int, int);
int (*table[2])(int) = {nullptr, wrong};
//! error@4:34
