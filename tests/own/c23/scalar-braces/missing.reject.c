// N3096 6.7.10. A trailing comma requires a preceding initializer.
void check(void) {
    int value = {,}; //! error
}
