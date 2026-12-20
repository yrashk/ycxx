// N3096 6.5.3.4. An unknown bound leaves the type incomplete.
int check(void) {
    return sizeof(int[]); //! error
}
