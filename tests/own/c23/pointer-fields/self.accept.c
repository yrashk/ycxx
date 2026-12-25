// N3096 6.2.1p7 and 6.7.2.3p5,13-14. The tag is visible while the structure is incomplete.
struct Node {
    struct Node *parent;
    struct Node *children[2];
};
