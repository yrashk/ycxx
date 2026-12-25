struct Node {
    int key;
    struct Node *left;
    struct Node *right;
};
typedef struct Node Entry;

int walk(const struct Node *node, int value);
int select_left(const Entry *node, int value);
int select_right(const Entry *node);
int local(int value);
int observe(Entry *child, int value);
int matches(const Entry *child);
