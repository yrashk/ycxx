// N3096 6.5.3.2 and 6.5.16.1. &other points to an object.
int (*slot)();
int (*other)(void);
void bad(void)
{
    slot = &other;
}
//! error[ycxx]@6:13
//! error[gcc]@6:10
//! error[clang]@6:10
