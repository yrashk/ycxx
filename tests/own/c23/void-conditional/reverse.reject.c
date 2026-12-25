// N3096 6.5.15. Discarding the result does not permit a lone void third operand.
// FLAGS: -pedantic-errors
void check(int flag) {
    flag ? ++flag : (void)0; //! error
}
