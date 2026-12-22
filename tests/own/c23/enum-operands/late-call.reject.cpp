// [basic.scope.pdecl] and [expr.call]. The argument precedes the enumerator.
int observe(int);
int check(void) {
    return observe(Later); //! error:20
}
enum { Later = -7 };
