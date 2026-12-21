// N3096 6.5.15. The first operand must have scalar type.
void tick(void);

void check(void) {
    tick() ? tick() : tick(); //! error
}
