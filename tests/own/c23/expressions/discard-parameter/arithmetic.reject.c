// N3096 6.5.6. Discarding the sum cannot make its void operand valid.
void ignore(int n) {
    (void)n + 1; //! error
}
