// N3096 6.7.10. An embedded zero still occupies an element.
void check(void) {
    static char text[2] = "a\0b"; //! error:27
}
