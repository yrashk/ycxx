struct Node;
struct Edges {
    int guard;
    struct Node *first;
    struct Node *second;
};
union Payload {
    int number;
    struct Edges edges;
};
struct Node {
    int leaf;
    union Payload payload;
};
int difference(const struct Node *node);
int change_first(const struct Node *node);
int change(struct Node *child);
