// N3096 6.5.2.2. The comma separates arguments. The first needs an integer.
void tick(void);
int combine(int a, int b);
int check(void) {
    return combine(((tick())), 2); //! error
}
