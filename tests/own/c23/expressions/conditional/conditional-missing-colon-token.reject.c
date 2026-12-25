int interrupted_choice(int choose)
{
    return choose ? 11 17; //! error[ycxx]@+0:24 //! error[gcc]@+0:23 //! error[clang]@+0:24
}
