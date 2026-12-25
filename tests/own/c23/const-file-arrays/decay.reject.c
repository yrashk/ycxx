// N3096 6.3.2.1 and 6.7.10. Decay preserves the element qualifier.
static const char text[] = "abc";

int read_first(void) {
    char *p = text; //! error
    return p[0];
}
