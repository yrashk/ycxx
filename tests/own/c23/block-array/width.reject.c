// N3096 6.7. These same-scope declarations disagree on the bound.
void check(void) {
    extern int data[2];
    extern int data[3]; //! error:16
}
