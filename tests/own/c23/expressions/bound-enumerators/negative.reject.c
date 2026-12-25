// N3096 6.6p8 and 6.7.6.2p1. This integer constant expression is negative.
enum { Offset = -2 };
void check(void) {
    int slots[1 + Offset]; //! error
}
