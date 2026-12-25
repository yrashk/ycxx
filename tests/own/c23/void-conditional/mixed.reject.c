// N3096 6.5.15. Both arms must be void if either arm is void.
// FLAGS: -pedantic-errors
void tick(void);

void check(int flag) {
    flag ? tick() : 1; //! error
}
