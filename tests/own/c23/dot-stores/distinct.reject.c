// N3096 6.2.7 and 6.5.16.1. Identical layout does not make the tags compatible.
struct Job { struct Job *prev; };
struct Task { struct Task *prev; };
int finish(struct Job *);
int check(void) {
    struct Job root;
    struct Task item;
    root.prev = &item;
    return finish(&root);
}
//! error[ycxx]@8:17
//! error[gcc]@8:15
//! error[clang]@8:15
