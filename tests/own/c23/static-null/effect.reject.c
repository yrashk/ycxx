// N3096 6.6. Even an assignment of nullptr cannot be evaluated here.
int *target;
void check(void) {
    static int *p = (target = nullptr); //! error
}
