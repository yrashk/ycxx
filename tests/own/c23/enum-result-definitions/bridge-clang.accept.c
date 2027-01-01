// N3096 6.2.7 and 6.9.1. An intervening int declaration tests the composite result.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4948 GCC preserves the first enum and rejects the distinct third declaration.
enum First { Low = -3 };
enum Other { High = -7 };
enum First trace(int n) { return n; }
int trace(int);
enum Other trace(int);
