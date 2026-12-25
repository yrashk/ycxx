// N3096 6.8.5. A typedef name alone is not a controlling expression.
void check(void) {
    for (typedef int T; T; ) {} //! error
}
