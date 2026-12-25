// N3096 6.5.16.1. The cursor cannot lose the link's pointee qualifier.
struct Node { const struct Node *prev; };
int check(struct Node *start) {
    struct Node *p = start;
    p = p->prev;
    return p == 0;
}
//! error[ycxx]@5:9
//! error[gcc]@5:7
//! error[clang]@5:7
