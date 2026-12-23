// [dcl.ptr] and [basic.types]. Only the second object has incomplete type.
struct Page;
int reserve(void) {
    struct Page *first, last; //! error
    return 0;
}
struct Page { int id; };
