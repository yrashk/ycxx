struct Node;
typedef struct Node Item;
typedef Item Entry;

int insert(Entry **link, Item *item, int code);
int probe(int left, const struct Node *const *slot, int right);

struct Node { int id; };
