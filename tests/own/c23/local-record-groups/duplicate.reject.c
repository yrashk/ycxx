// N3096 6.7p3. Both declarations of item occupy the same ordinary scope.
struct Page { int id; };
int reserve(void) {
    struct Page item, *item; //! error:24
    return 0;
}
