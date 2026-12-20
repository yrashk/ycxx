// N3096 6.8.4.1. A void expression is not a scalar condition.
void tick(void);
int check(void) {
    if (tick()) return 1; //! error
    else return 2;
}
