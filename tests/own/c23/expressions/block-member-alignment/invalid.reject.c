// N3096 6.2.8 and 6.7.5. Three is not a valid alignment.
int invalid(void)
{
    struct Row { alignas(3) int value; };
    return 0;
}
//! error[ycxx]@4:26
//! error[gcc]@4:12
//! error[clang]@4:18
