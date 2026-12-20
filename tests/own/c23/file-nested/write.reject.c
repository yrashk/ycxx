// N3096 6.7.6.1. Dereferencing the result yields a const pointer.
int *const *view(void);
void check(void) {
    *view() = nullptr; //! error
}
