// N3096 6.7.6.2. Check the inner bound of the pointed-to array.
int width(void) {
    return sizeof(int (*)[2][-1]); //! error
}
