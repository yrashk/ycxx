// N3096 6.5.2.3 and 7.21. Dot requires a record at the current step.
struct Node { int value; };
struct Link { struct Node *node; };
enum { Bad = __builtin_offsetof(struct Link, node.value) };
//! error[ycxx]@4:51
//! error[gcc]@4:14
//! error[clang]@4:51
