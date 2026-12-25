// N3096 6.3.2.2. A grouped void call cannot control a branch.
void tick(void);
int check(void) {
    if (((tick()))) return 1; //! error
    return 0;
}
