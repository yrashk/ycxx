// N3096 6.7.10. The string initializes the entire array.
void check(void) {
    static unsigned char text[5] = {"ab", 7}; //! error
}
