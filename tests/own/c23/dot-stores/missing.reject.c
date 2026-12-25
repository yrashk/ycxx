// N3096 6.5.2.3. Lookup uses the named structure's members.
struct Job { int id; };
int finish(struct Job *);
int check(void) {
    struct Job root;
    root.code = 7;
    return finish(&root);
}
//! error[ycxx]@6:10
//! error[gcc]@6:9
//! error[clang]@6:10
