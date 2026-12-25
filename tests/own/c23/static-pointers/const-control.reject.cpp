// [dcl.init]. A const pointer definition needs an initializer in C++.
// FLAGS: -pedantic-errors
void check() {
    static int *const fixed; //! error
}
