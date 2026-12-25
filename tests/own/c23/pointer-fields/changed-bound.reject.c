// N3096 6.7.2.3p1 and 6.7.6.2p6. Constant bounds must agree.
struct Node { struct Node *children[2]; };
struct Node { struct Node *children[3]; }; //! error
