// N3096 6.2.1 and 6.5.2.2. The parameter hides the factory.
typedef int (*Poll)(void);
Poll choose(int);
void bad(int choose)
{
    Poll p = choose(1);
}
//! error[ycxx]@6:14
//! error[gcc]@6:14
//! error[clang]@6:20
