// N3220 6.7.7.3p1. A constant bound must also be positive at block scope.
int bad(void)
{
    struct Grid {
        int (*row)[-1];
    };
    return 0;
}
//! error[gcc]@5:15
//! error[clang]@5:20
//! error[ycxx]@5:20
