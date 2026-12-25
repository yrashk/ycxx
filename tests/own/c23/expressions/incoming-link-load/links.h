struct Node { int value; };
typedef struct Node Entry;
typedef struct Opaque Opaque;

int matches(struct Node **link, struct Node *expected);
int views(const Entry *const *link, const Entry *expected);
int pending(Opaque **link, Opaque *expected);
