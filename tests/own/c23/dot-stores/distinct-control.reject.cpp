// [expr.ass] and [conv.ptr]. The source and target pointer types are unrelated.
struct Job { struct Job *prev; };
struct Task { struct Task *prev; };
int finish(struct Job *);
int check(void) {
    struct Job root;
    struct Task item;
    root.prev = &item; //! error
    return finish(&root);
}
