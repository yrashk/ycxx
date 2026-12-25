// N3096 6.5.16.1. The special conversion for void pointers does not extend to void **.
void check(int **p) {
    void **q = p; //! error
}
