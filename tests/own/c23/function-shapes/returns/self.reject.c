// N3096 6.2.1 and 6.5.2.2. The new slot already hides the factory.
// Its zero-parameter signature makes the call invalid before evaluation.
typedef int (*Poll)(void);
Poll choose(int);
void bad(void)
{
    Poll choose = choose(1);
}
//! error[ycxx]@7:19
//! error[gcc]@7:19
//! error[gcc]@7:19
//! error[clang]@7:26
