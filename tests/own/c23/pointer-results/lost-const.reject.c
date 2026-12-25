// FLAGS: -pedantic-errors
// N3096 §§6.5.16.1p1, 6.8.6.4p3. Return conversion loses const.
char *expose(const char *p) {
    return p; //! error@4:12
}
