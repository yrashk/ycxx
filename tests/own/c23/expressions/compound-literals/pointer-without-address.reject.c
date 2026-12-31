// WG14 N3096 §§6.2.4, 6.5.2.5 and 6.7.10.
// FLAGS: -pedantic-errors

int change_literal(int *address);

int main(void)
{
    return change_literal((int){4});
}
//! error[ycxx]@8:27
//! error[gcc]@8:32
//! error[clang]@8:27
