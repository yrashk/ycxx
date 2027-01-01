// [dcl.type.decltype]. Inspect declared qualifiers before lvalue conversion.
struct Node;
struct Other;
typedef struct Node *Link;
extern Link const first;
extern const Node *next;
static_assert(__is_same(decltype(first), Node *const));
static_assert(!__is_same(Link, Other *));
static_assert(__is_same(decltype(next), const Node *));
