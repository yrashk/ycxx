// [expr.call]. Distinct tags cannot substitute for one another.
struct Node;
struct Other;
int pick(Other *);
int bad(Node *p) { return pick(p); } //! error
