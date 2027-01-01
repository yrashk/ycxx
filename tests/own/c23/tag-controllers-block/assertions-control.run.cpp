// [dcl.pre]. Use the C++ spelling and check the enumerator value directly.
// EXIT: 0
enum { Ready = 3 };
static_assert(Ready == 3, "ready");
int main() {
    enum { Limit = 7 };
    static_assert(Limit == 7, "limit");
    static_assert(Ready == 3);
    return 0;
}
