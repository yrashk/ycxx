// N3096 6.2.7, 6.5.2.2p2 and 6.5.16.1p1. Matching fields do not make these tags compatible.
struct Left { int value; };
struct Right { int value; };
void receive(struct Left *, struct Right *);
void relay(struct Left *first, struct Left *second) {
    receive(first, second); //! error:20
}
