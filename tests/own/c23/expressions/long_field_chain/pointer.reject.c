// N3096 6.5.16.1. A pointer cannot be assigned to an int.
struct Row { int a, b, c, d; };
void fill(struct Row *p, int *value) {
    p->a = p->b = p->c = p->d = value;
}
//! error[ycxx]@4:33
//! error[gcc]@4:31
//! error[clang]@4:31
