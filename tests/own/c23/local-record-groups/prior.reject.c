// N3096 6.2.1 and 6.7p3. An intervening statement does not introduce a scope.
struct Page { int id; };
int reserve(int count) {
    struct Page first;
    count = 7;
    struct Page last, first; //! error:23
    return count;
}
