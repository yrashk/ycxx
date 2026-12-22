// N3220 6.10.5 and 6.7.7.1p6. The closing parenthesis prevents macro invocation.
#define inspect(x) ((x) + 1)
extern long (inspect)(int value);
#undef inspect
long inspect(int);
