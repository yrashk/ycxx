// N3096 6.3.2.2. A grouped void call supplies no assignment value.
void tick(void);
void check(int n) {
    n = ((tick())); //! error
}
