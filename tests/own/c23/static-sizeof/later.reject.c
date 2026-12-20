// N3096 6.2.1. A later automatic object is not visible yet.
void check(void) {
    static int n = sizeof later; //! error:27
    int later;
}
