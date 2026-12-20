// N3096 6.5.6. Unevaluated operands must still satisfy addition constraints.
int check(void) {
    return sizeof((void)1 + 2); //! error
}
