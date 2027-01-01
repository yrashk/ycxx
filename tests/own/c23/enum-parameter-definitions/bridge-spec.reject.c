// N3096 6.2.7 and 6.9.1. An intervening int declaration tests the composite parameter.
// FLAGS: -fcompat=spec -pedantic-errors
// XFAIL: clang #4947 Clang selects the integer and accepts the distinct third declaration.
enum First { Low = -3 };
enum Other { High = -7 };
int trace(enum First);
int trace(int n) { return n; }
int trace(enum Other); //! error:5
