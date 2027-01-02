// N3096 6.5.16.1. The return types are incompatible.
int *sample(void);
int (*slot)(void);
void bad(void)
{
    slot = sample;
}
//! error[ycxx]@6:12
//! error[gcc]@6:10
//! error[clang]@6:10
