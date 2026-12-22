// N3096 6.7.6.2p1. A complete pointer element type cannot justify a zero bound.
struct Node {
    struct Node *parent;
    struct Node *children[0]; //! error
};
