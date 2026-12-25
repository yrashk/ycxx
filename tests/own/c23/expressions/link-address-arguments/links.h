struct Node {
    int key;
    struct Node *left;
    struct Node *right;
};
typedef struct Node Entry;

int append(struct Node **link, struct Node *item);
int start(Entry *item);
int fresh(Entry *item);
int member(Entry *item);
int inspect(const Entry *node, Entry *item);
int put(Entry **slot, Entry *item);
int attach(Entry **slot, Entry *owner, Entry *item);
int check(Entry *const *slot, Entry *item);
