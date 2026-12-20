// N3096 6.7.6. A pointer group needs a matching close parenthesis.
void check(void) {
    int (*p; //! error
}
