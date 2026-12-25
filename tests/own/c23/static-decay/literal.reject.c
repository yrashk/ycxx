// N3096 6.4.5 and 6.5.16.1. An ordinary string supplies char elements.
void check(void) {
    static int *p = "xy"; //! error
}
