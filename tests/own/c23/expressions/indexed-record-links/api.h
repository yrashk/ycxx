struct Node {
    int key;
    struct Node *next;
    const struct Node *previous;
};

struct Chain {
    int count;
    struct Node entries[3];
};

int connect_nodes(struct Chain *chain, struct Node *root);
int check_links(void);
