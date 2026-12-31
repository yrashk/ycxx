// N3096 6.5.2.3. Each member must belong to the pointed-to structure.
struct Row { int a, b, d; };
void fill(struct Row *p) {
    p->a = p->b = p->c = p->d = 7;
}
//! error[ycxx]@4:22
//! error[gcc]@4:20
//! error[clang]@4:22
