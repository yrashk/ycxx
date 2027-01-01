// [basic.link]. The final pointer cannot name a different tag.
struct Other;
struct Node { int count; } *head, node, *tail;
extern struct Other *tail; //! error
