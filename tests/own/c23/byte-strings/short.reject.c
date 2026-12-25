// N3096 6.7.10. The embedded zero still occupies an element.
int check(void) {
    unsigned char row[2] = "a\0b"; //! error:28
    return row[0];
}
