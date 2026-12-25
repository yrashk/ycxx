// [dcl.init]. A const pointer definition in C++ needs an initializer.
// FLAGS: -pedantic-errors
static int *const fixed; //! error
