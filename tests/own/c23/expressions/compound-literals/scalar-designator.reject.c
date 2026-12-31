// WG14 N3096 §§6.2.4, 6.5.2.5 and 6.7.10.
// FLAGS: -pedantic-errors

int main(void)
{
    return (int){[0] = 4};
}
//! error[ycxx]@6:18
//! error[gcc]@6:19
//! error[clang]@6:12
