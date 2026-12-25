// N3096 6.5.2.2p2. The comma separates two arguments and the first must be an int.
void tick(void);
int combine(int a, int b);
int call(void) {
    return combine(tick(), 2); //! error
}
