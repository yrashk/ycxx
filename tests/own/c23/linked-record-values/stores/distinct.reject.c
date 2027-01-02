// N3096 6.5.16.1. The global destination and the source use different tags.
struct Source { int n; };
struct Target { int n; };
struct Target output;
void bad(void)
{
    struct Source input = { 3 };
    output = input;
}
//! error[ycxx]@8:14
//! error[gcc]@8:14
//! error[clang]@8:12
