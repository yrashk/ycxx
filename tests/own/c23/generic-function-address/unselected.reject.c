// N3096 6.5.1.1 and 6.5.2.1. Even the unselected arm must have a valid controller.
int f(int);
int bad(void)
{
    return _Generic(0, int: 1, default:
                    _Generic(&f[0], int (*)(int): 1));
}
//! error[ycxx]@6:32
//! error[gcc]@6:32
//! error[clang]@6:31
