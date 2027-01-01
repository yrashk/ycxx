// [dcl.pre]. The condition must be constant and true.
void check(int value) {
    static_assert(value); //! error
}
