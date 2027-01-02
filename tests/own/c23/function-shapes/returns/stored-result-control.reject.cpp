// N3096 6.5.16.1 and 6.7.10, [dcl.init]. The callback returns long.
typedef int (*Poll)(void);
long (*choose(int))(void);
void bad(void)
{
    Poll saved = choose(1);
}
//! error[ycxx]@6:18
//! error[gcc]@6:24
//! error[clang]@6:10
