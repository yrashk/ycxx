// N3096 6.5.16.1. Distinct unions with the same member cannot be assigned.
union First { int x; };
union Second { int x; };
union Second seed = { 17 };
int bad(void)
{
    union First copy = { 3 };
    copy = seed;
    return copy.x;
}
//! error[ycxx]@8:12
//! error[gcc]@8:12
//! error[clang]@8:10
