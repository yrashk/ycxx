struct Node {
    struct Node *const *volatile previous;
    int marker;
};
