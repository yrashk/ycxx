// N3096 6.2.1 and 6.5.2.2. The nearest declaration is an object.
enum Depth : int { Lower = -781 };
int inspect(enum Depth);
int test(void)
{
    enum Depth value = Lower;
    enum Depth inspect = Lower;
    return inspect(value);
}
//! error[ycxx]@8:12
//! error[gcc]@8:12
//! error[clang]@8:19
