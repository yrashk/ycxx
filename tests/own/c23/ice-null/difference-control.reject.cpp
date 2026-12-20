// [conv.ptr]. Subtraction does not produce an integer literal.
// FLAGS: -pedantic-errors
int *absent() {
    return 4 - 4; //! error
}
