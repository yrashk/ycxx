// N3220 6.2.7, 6.5.17.2 and 6.7.11. Identical member declarations do not make the tags compatible.
struct Node { int value; };
struct Other { int value; };
int check(struct Other **link)
{
    struct Node *node = *link;
    return node == 0;
}
//! error[ycxx]@6:25
//! error[gcc]@6:25
//! error[clang]@6:18
