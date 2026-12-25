// N3096 6.2.1p7 and 6.7.6.2p1. The earlier array hides the integer constant.
enum { Width = 3 };
void check(void) {
    int Width[Width], slots[Width]; //! error
}
