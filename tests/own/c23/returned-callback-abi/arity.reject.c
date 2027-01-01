// N3096 6.5.2.2. Only the first parameter list is empty.
int (*pick(void))(int);
int bad(void)
{
    return pick()();
}
//! error[gcc]@5:12
//! error[clang]@5:19
//! error[ycxx]@5:19
