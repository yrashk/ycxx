// N3096 6.7.11. Both spellings can use earlier enumerators.
// EXIT: 0
enum { Ready = 3 };
_Static_assert(Ready == 3, "ready");
int main(void) {
    enum { Limit = 7 };
    static_assert(Limit == 7, "limit");
    _Static_assert(Ready == 3);
    static_assert(_Generic(Ready, int: 1, default: 0));
    return 0;
}
