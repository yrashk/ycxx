// N3096 6.7.1. These storage-class specifiers cannot be combined.
int value;
void check(void) {
    extern static int value; //! error
}
