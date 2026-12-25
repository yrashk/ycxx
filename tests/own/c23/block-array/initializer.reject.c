// N3096 6.7.10. A linked object cannot have a block-scope initializer.
void check(void) {
    extern int data[2] = {1, 2}; //! error
}
