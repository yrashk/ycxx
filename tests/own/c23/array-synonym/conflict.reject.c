// N3096 6.7.8. The repeated block name changes element qualification.
void check(void) {
    typedef int Row[2];
    typedef Row View;
    typedef const Row View; //! error:23
}
