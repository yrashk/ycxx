// N3096 §6.5.13p2. Short circuiting does not relax the operand constraint.
void observe(int *p);
int invalid(int *p) {
    return 0 && observe(p); //! error
}
