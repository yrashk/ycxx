// N3096 6.2.1 and 6.7p3. The outer block shares the parameter's scope.
struct Item { int value; };
int reserve(int current) {
    struct Item current; //! error:17
    return 0;
}
