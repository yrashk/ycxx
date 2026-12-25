// N3096 6.2.7 and 6.7.10. Equal layouts do not imply compatible pointer types.
struct Node { int id; };
struct Other { int id; };
int check(void) {
    struct Other item;
    struct Node *p = &item;
    return p == 0;
}
//! error[ycxx]@6:22
//! error[gcc]@6:22
//! error[clang]@6:18
