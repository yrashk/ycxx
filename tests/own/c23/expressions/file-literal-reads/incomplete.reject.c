// N3096 6.5.2.3. A pointer declaration does not complete its referent.
struct Pending;
extern struct Pending *current;
int bad(void)
{
    return current->value;
}
//! error[ycxx]@6:12
//! error[gcc]@6:19
//! error[clang]@6:19
