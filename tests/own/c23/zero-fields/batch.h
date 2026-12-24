struct Node {
    struct Node *next;
    unsigned int mark;
};

struct Batch {
    int code;
    int lanes[3];
    struct Node entries[2];
    int *slots[3];
    unsigned long stamp;
};
