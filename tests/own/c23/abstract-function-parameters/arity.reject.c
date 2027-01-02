// N3096 6.2.7 and 6.7.6.3. An empty argument list cannot replace a unary callback.
int apply(int (int), int);
int apply(int (*)(void), int);
//! error@3:5
