// N3096 6.6. Reading a stored pointer cannot form a static initializer.
void check(void) {
    static int cell;
    static int *p = &cell;
    static int *copy = p; //! error:24
}
