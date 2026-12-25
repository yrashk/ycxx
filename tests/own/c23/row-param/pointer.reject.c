// N3096 6.5.16. The parameter itself is const.
void skip(int (*const a)[3]) {
    a = a + 1; //! error
}
