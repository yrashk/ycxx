struct Node;
struct Links {
    int guard;
    struct Node *left;
    struct Node *right;
};
union Payload {
    int number;
    struct Links links;
};
struct Node {
    int prefix;
    union Payload data;
    int suffix;
};
int check_links(struct Node *p, struct Node *a, struct Node *b);
int check_number(struct Node *p);
int exercise(void);
