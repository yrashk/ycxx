// N3096 6.7 and 6.7.2.3. The second declarator needs a complete object type.
struct Page;
int reserve(void) {
    struct Page *first, last; //! error:25
    return 0;
}
struct Page { int id; };
