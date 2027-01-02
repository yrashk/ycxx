// N3096 6.5.16.1. Only the function parameter count differs.
typedef int (*Poll)(void);
int sample(int);
void bad(void)
{
    Poll slot;
    slot = sample;
}
//! error[ycxx]@7:12
//! error[gcc]@7:10
//! error[clang]@7:10
