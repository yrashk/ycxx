// N3096 6.2.7 and 6.5.16.1. The link points to an unrelated structure.
struct Other;
struct Node { struct Other *prev; };
int check(struct Node *start) {
    struct Node *p = start;
    p = p->prev;
    return p == 0;
}
//! error[ycxx]@6:9
//! error[gcc]@6:7
//! error[clang]@6:7
