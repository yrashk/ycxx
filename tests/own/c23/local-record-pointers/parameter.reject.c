// N3096 6.2.1 and 6.7p3. The outer block cannot redeclare its parameter.
struct Item;
int measure(int current) {
    struct Item *current; //! error:18
    return 0;
}
