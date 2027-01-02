// N3096 6.5.2.2. The factory takes exactly one argument.
typedef int (*Poll)(void);
Poll choose(int);
void bad(void)
{
    Poll p = choose(1, 2);
}
//! error[ycxx]@6:24
//! error[gcc]@6:14
//! error[clang]@6:24
