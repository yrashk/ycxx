// N3220 6.2.1 and 6.5.3.3. A visible local object hides the file-scope function.
unsigned int make(int);
enum { Flag = 64 };
unsigned long wide(void)
{
    int make = 7;
    unsigned int word = Flag | make(1);
    return word;
}
//! error[ycxx]@7:32
//! error[gcc]@7:32
//! error[clang]@7:36
