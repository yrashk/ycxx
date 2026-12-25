// N3096 6.7. A no-linkage local cannot share the scope of the extern name.
void declare(void) {
    extern int value;
    int value; //! error:9
}
