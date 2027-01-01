// N3096 6.2.7 and 6.9.1. An intervening int declaration tests the composite result.
// FLAGS: -fcompat=spec -pedantic-errors
// XFAIL: clang #4948 Clang selects the integer and accepts the distinct third declaration.
enum First { Low = -3 };
enum Other { High = -7 };
enum First trace(int n) { return n; }
int trace(int);
enum Other trace(int); //! error:12
