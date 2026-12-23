// N3096 6.5.16p2. A const member is not a modifiable lvalue.
struct Job { const int id; };
int finish(struct Job *);
int check(void) {
    struct Job root;
    root.id = 7;
    return finish(&root);
}
//! error[ycxx]@6:10
//! error[gcc]@6:13
//! error[clang]@6:13
