// N3096 6.3.2.2. A grouped void cast supplies no arithmetic operand.
int check(int n) {
    return (((void)n)) + 1; //! error
}
