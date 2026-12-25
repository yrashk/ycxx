// [conv.ptr]. Returning to an object pointer requires an explicit conversion.
// FLAGS: -pedantic-errors
int *restore(int *p) {
    return (void *)p; //! error
}
