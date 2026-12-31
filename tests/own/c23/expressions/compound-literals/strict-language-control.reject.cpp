// C++ [expr.cast] and [expr.type.conv].
// FLAGS: -pedantic-errors

int main(void)
{
    return (int){13};
}
//! error[ycxx]@6:13
//! error[ycxx]@6:16
//! error[ycxx]@6:20
//! error[gcc]@6:20
//! error[clang]@6:12
