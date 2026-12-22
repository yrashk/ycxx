// N3220 6.2.3p1, 6.7.3.4p4-5 and 6.7.7.4p14. Only the parameter's top-level const drops.
typedef const struct Node *Node;
typedef Node View;
int probe(View const);
struct Node { int value[2]; };
typedef const struct Node *Node;
int probe(Node);
