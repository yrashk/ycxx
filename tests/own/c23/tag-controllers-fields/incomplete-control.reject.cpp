// [expr.ref]. Lookup also applies in decltype.
struct Node;
typedef decltype(Node::prev) Bad; //! error
