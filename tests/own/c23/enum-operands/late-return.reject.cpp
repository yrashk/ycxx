// [basic.scope.pdecl] and [stmt.return]. The return precedes the enumerator.
int check(void) {
    return Later; //! error:12
}
enum { Later = -7 };
