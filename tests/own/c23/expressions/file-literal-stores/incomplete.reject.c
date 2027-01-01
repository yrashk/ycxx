// N3096 6.5.2.3. The declaration supplies no members to select.
struct Pending;
extern struct Pending *slot;
int bad(int n)
{
    slot->value = n;
    return n;
}
//! error[ycxx]@6:5
//! error[gcc]@6:9
//! error[clang]@6:9
