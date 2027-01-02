// N3096 6.7.6.3 and 6.7.10, [dcl.init]. The result requires an argument.
int (*choose(int))(int);
void bad(void)
{
    int (*saved)(void) = choose(1);
}
//! error[ycxx]@5:26
//! error[gcc]@5:32
//! error[clang]@5:11
