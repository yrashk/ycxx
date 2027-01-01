// N3096 6.2.7 and 6.7.6.3. The returned callback must accept one argument.
typedef int (*Action)(int);
Action pick(void);
int (*pick(void))(int, int);
//! error@4:7
