// N3096 6.7.2.3. The visible tag denotes a structure.
struct Ticket { int value; };
int bad(void)
{
    union Ticket item;
    return 0;
}
//! error[ycxx]@5:11
//! error[gcc]@5:11
//! error[gcc]@5:18
//! error[clang]@5:5
