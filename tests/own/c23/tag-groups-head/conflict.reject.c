// N3096 6.2.7. The final pointer cannot name a different tag.
struct Other;
struct Node { int count; } *head, node, *tail;
extern struct Other *tail;
//! error@4:22
