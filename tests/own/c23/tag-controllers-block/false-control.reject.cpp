// [dcl.pre]. The condition must be constant and true.
void check(int value) {
    static_assert(0, "failure"); //! error
}
