// [expr.ref] and [expr.unary.op]. Name the first arm explicitly in C++.
struct Small { int i; int j; };
struct Wide { long k; long l; };
struct View {
    union { Small s; Wide w; };
    int m;
};
const int *first(const View *p) { return &p->s.i; }
const long *wide(const View *p) { return &p->w.k; }
