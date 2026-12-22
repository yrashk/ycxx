// [basic.lookup.elab] and [dcl.typedef]. The local typedef names a class in another scope.
struct Item;
void check() {
    typedef ::Item Item;
    struct Item *p; //! error
}
