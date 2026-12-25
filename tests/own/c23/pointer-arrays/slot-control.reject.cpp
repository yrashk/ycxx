// [expr.assign]. The pointer slot itself is const.
void check(int *p) {
    int *const items[] = {p};
    items[0] = nullptr; //! error
}
