// N3096 6.3.2.2. A comma ending in void cannot provide an integer.
void tick(void);
int check(int n) {
    return ((++n, (tick()))); //! error
}
