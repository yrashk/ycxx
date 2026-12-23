// N3096 6.7p3. Repeating a local with the same type still conflicts.
struct Item;
int measure(void) {
    struct Item *current;
    struct Item *current; //! error:18
    return 0;
}
