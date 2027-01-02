// N3096 6.2.1. The first parameter hides the typedef in the next declaration.
typedef int Fn(int);
int apply(Fn Fn, Fn next);
//! error@3:18
