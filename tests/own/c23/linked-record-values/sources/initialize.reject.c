// N3096 6.7.10. Identical layouts do not make different tags compatible.
struct Point { int x; };
struct Value { int x; };
struct Value seed = { 5 };
int bad(void)
{
    struct Point p = seed;
    return p.x;
}
//! error[ycxx]@7:22
//! error[gcc]@7:22
//! error[clang]@7:18
