// N3096 6.7.10. An excess scalar clause cannot start a new declarator.
// FLAGS: -pedantic-errors
int bad(int n)
{
    int a = (int){n}, b = (int){3, 5};
    return a + b;
}
//! error@5:36
