// N3096 6.7.10. An object with linkage cannot have a block-scope initializer.
int value;
void check(void) {
    extern int value = 3; //! error
}
