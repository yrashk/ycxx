// N3096 §6.5.3.3p1. Logical negation needs a scalar operand.
void observe(int *p);
int invalid(int *p) {
    return !observe(p); //! error@4:12
}
