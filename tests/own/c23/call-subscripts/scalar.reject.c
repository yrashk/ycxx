// N3096 6.5.2.1p1. Neither subscript operand has pointer type.
int count(void);
void update(void) {
    count()[0] += 1; //! error
}
