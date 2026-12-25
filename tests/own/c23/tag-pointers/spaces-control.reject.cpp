// [dcl.typedef]. The class name cannot be reused as an alias for a pointer to that class.
struct Node;
typedef const struct Node *Node; //! error:28
