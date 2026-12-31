// N3096 6.5.16. Each left operand must be a modifiable lvalue.
struct Row { int a, b; const int c; int d; };
void fill(struct Row *p) {
    p->a = p->b = p->c = p->d = 5;
}
//! error[ycxx]@4:22
//! error[gcc]@4:24
//! error[clang]@4:24
