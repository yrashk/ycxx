// N3096 6.5.16. A slot can point to a const object.
void overwrite(void) {
    typedef const int *View[1];
    const int n = 7;
    View items = {&n};
    *items[0] = 4; //! error
}
