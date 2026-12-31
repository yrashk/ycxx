// N3096 6.2.1. A declaration after the initializer does not introduce its target in time.
typedef int (*Action)(int);
Action slot = adjust;
int adjust(int);
//! error@3:15
