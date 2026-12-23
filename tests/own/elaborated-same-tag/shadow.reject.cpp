// [basic.lookup.elab]. A local type declaration hides the outer class.
typedef struct Item Item;
void check() {
    typedef int Item;
    struct Item *p; //! error
}
