// N3220 6.5.3.3 and 6.5.17.2. The callback cannot receive a writable pointer here.
typedef int (*Change)(void *);
struct Record {
    Change change;
    const void *context;
};

int apply(struct Record *p) {
    return p->change(p->context);
}
//! error[ycxx]@9:25
//! error[gcc]@9:23
//! error[clang]@9:22
