// [dcl.link] and [dcl.fct]. The adjusted C parameter is an ordinary pointer.
extern "C" int select_value(const int *a, int index) {
    return a[index];
}
