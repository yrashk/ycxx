struct Node {
    int id;
    struct Node *prev, *next;
};

struct Index {
    int marker;
    const struct Item **slot, *const head, *volatile *const tail, *last;
    int end;
};

struct Item { int key; };
