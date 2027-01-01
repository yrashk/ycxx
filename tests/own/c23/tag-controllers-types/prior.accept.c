// N3096 6.5.1.1. Conversion drops the pointer qualifier and preserves the target qualifier.
struct Node;
struct Other;
typedef struct Node *Link;
extern Link const first;
extern const struct Node *next;
static_assert(_Generic(first, struct Other *: 0, Link: 1));
static_assert(_Generic(next, Link: 0, const struct Node *: 1));
