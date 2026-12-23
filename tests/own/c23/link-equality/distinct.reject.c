// N3096 6.5.9p2. Equal layouts do not make distinct pointee types compatible.
struct Node { struct Node *next; };
struct Other { struct Other *next; };
int check(void) {
    struct Node a;
    struct Other b;
    a.next = &a;
    return a.next == &b;
}
//! error[ycxx]@8:22
//! error[gcc]@8:19
//! error[clang]@8:19
