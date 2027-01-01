// N3096 6.5.9. The two incomplete structure tags are distinct.
// FLAGS: -pedantic-errors
struct Node;
struct Other;
struct Node *p;
struct Other *q;
int bad(void) { return p == q; }
//! error[gcc]@7:26
//! error[clang]@7:26
//! error[ycxx]@7:29
