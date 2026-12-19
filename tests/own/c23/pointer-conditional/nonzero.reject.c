// N3096 6.5.15p3. An unselected arm still has to satisfy the constraints.
int *choose(int *p) {
    return 1 ? p : 1; //! error
}
