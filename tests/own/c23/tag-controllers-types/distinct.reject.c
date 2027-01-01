// N3096 6.5.1.1. No association matches this pointer.
struct Node;
struct Other;
int bad(struct Node *p) {
    return _Generic(p, struct Other *: 1);
}
//! error[ycxx]@5:21
//! error[gcc]@5:21
//! error[clang]@5:21
