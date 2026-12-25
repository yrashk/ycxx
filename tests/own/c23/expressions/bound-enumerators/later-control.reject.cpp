// [basic.scope.pdecl] and [dcl.array]. The enumerator is declared too late.
void check() {
    int slots[Width]; //! error
}
enum { Width = 3 };
