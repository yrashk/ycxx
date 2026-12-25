// N3096 6.5.2.1 and 6.7.10. A character value cannot initialize a pointer here.
void check(void) {
    const char *items[1] = {"abc"[0]}; //! error:29
}
