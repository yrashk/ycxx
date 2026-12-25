// N3096 6.5.16.1. Qualification cannot be added two indirections away.
void check(int **p) {
    const int **q = p; //! error
}
