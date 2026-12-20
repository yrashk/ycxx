// N3096 6.5.3.3. Bitwise complement requires an integer.
int invert(void) {
    return ~nullptr; //! error
}
