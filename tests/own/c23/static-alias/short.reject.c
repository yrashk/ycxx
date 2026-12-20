// N3096 6.7.10. The embedded zero also needs an element.
typedef signed char Tag[2];
void check(void) {
    static Tag text = "x\0y"; //! error:23
}
