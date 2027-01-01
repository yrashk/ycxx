// [expr.ref]. Lookup also applies in decltype.
struct Node { struct Node *next; };
typedef decltype(Node::prev) Bad; //! error
