// [dcl.init.list]. A runtime int narrows in this list initializer.
// FLAGS: -pedantic-errors
void check(int n) {
    unsigned char bytes[2] = {n}; //! error
}
