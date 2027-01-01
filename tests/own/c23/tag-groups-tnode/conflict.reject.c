// N3096 6.2.7. The second declarator already names a pointer.
struct Node { int count; };
typedef struct Node Node;
Node s, *sp;
extern struct Node sp;
//! error@5:20
