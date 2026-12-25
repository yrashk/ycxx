// N3220 6.3.2.1, 6.5.17.2 and 6.7.11. Reading a const slot preserves the referent qualifier.
typedef struct Node Entry;
int check(const Entry *const *link)
{
    Entry *node = *link;
    return node == 0;
}
//! error[ycxx]@5:19
//! error[gcc]@5:19
//! error[clang]@5:12
