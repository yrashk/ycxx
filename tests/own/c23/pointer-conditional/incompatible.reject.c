// N3096 6.5.15p3. Neither arm is a pointer to void.
void *choose(int pick, int *p, unsigned int *q) {
    return pick ? p : q; //! error
}
