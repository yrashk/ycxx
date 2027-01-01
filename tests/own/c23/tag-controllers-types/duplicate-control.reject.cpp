// [basic.def]. The alias and the tag produce identical function signatures.
struct Node;
typedef struct Node *Link;
int pick(Link) { return 1; }
int pick(Node *) { return 2; } //! error
