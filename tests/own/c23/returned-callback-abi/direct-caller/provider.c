// N3096 6.7.6.3 and 6.9.1. Return the function designator through the alias.
typedef int (*Action)(int);
int twice(int n) { return n + n; }
Action pick(void) { return twice; }
