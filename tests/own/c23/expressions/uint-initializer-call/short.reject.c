// N3220 6.5.3.3. The fixed prototype requires exactly two arguments.
unsigned int make(int, int);
enum { Flag = 64 };
unsigned long wide(void)
{
    unsigned int word = make(Flag);
    return word;
}
//! error[ycxx]@6:34
//! error[gcc]@6:25
//! error[clang]@6:34
