// N3096 6.2.7 and 6.5.16.1. Matching layouts do not make distinct tags compatible.
struct Link { struct Link *next; };
struct Other { struct Other *next; };
void change(struct Link *p, struct Other *other) {
    p->next = other;
}
//! error[ycxx]@5:15
//! error[gcc]@5:13
//! error[clang]@5:13
