// N3096 6.3.2.1 and 6.7.10. Array conversion preserves element qualification.
const char text[] = {'x', 'y'};
int first(void) {
    char *p = text; //! error
    return p[0];
}
