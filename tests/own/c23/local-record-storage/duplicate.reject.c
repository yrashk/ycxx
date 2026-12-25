// N3096 6.7p3. Two objects with no linkage cannot share a name in this block.
struct Item { int value; };
int reserve(void) {
    struct Item current;
    struct Item current; //! error:17
    return 0;
}
