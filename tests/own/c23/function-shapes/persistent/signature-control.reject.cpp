// N3096 6.7.6.3 and 6.7.10. [dcl.fct], [dcl.init].
typedef int (*Poll)(void);
int combine(int n) { return n; }
void bad(void)
{
    static Poll slot = &combine;
}
//! error[ycxx]@6:24
//! error[gcc]@6:24
//! error[clang]@6:17
