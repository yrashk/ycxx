struct Node {
    struct Node *next;
    unsigned int mark;
    int delta;
};
struct Chain {
    int prefix;
    struct Node entries[3];
    int suffix;
};

int sample(const struct Chain *chain, int i);
int check(void);
int populate(struct Chain *chain);
