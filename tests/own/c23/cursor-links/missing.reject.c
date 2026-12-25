// N3096 6.5.2.3. Lookup must use the intermediate receiver's type.
struct Leaf { int id; };
struct Node { struct Leaf *prev; struct Node *next; };
int check(struct Node *p) {
    return p->prev->next == p;
}
//! error[ycxx]@5:21
//! error[gcc]@5:19
//! error[clang]@5:21
