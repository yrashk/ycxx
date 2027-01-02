// N3096 6.7.6.3. Empty parameter lists specify no arguments.
int ping(void) { return 37; }
int bad(void)
{
    int (*slot)() = ping;
    return slot(1);
}
//! error[ycxx]@6:17
//! error[gcc]@6:12
//! error[clang]@6:17
