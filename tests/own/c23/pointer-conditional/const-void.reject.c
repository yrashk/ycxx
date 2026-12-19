// N3096 6.5.15p7 and 6.8.6.4. The void result retains the object's qualifier.
void *choose(int pick, void *p, const int *q) {
    return pick ? p : q; //! error
}
