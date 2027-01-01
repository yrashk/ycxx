// N3096 6.5.9. One is not a null pointer constant.
// FLAGS: -pedantic-errors
struct Node;
struct Node *p;
int bad(void) { return p == 1; }
//! error[gcc]@5:26
//! error[clang]@5:26
//! error[ycxx]@5:29
