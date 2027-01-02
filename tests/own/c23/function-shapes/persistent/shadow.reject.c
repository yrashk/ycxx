// N3096 6.2.1 and 6.7.10. [basic.scope.block], [dcl.init].
typedef int (*Poll)(void);
int first(void) { return 13; }
void bad(int first)
{
    static Poll slot = first;
}
//! error[ycxx]@6:24
//! error[gcc]@6:24
//! error[gcc]@6:24
//! error[clang]@6:17
//! error[clang]@6:24
