// N3096 6.5.6. Pointer addition requires a complete pointed-to object type.
// FLAGS: -pedantic-errors
struct Node;
struct Node *p;
int bad(void) { return p + 1 == 0; }
//! error@5:26
