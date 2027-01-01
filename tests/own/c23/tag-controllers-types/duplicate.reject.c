// N3096 6.5.1.1. Both associations name the same pointer type.
struct Node;
typedef struct Node *Link;
int bad(Link p) {
    return _Generic(p, Link: 1, struct Node *: 2);
}
//! error[ycxx]@5:33
//! error[gcc]@5:33
//! error[clang]@5:33
