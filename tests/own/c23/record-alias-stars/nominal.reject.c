// N3096 6.2.7 and 6.5.16.1. The two records have identical layout and distinct tags.
typedef struct Page { int id; } Page;
struct Book { int id; };
struct Cache { Page *entry; };
void change(struct Cache *p, struct Book *other) {
    p->entry = other;
}
//! error[gcc]@6:14
//! error[clang]@6:14
//! error[ycxx]@6:16
