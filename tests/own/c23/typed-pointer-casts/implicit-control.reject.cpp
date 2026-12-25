// [conv.ptr]. An implicit conversion cannot restore an object pointer in C++.
// FLAGS: -pedantic-errors
short *restore(void *p) {
    return p; //! error
}
