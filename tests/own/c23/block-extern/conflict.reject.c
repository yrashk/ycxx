// N3096 6.7. A no-linkage local cannot share its scope with another declaration of the name.
int value;
void check(void) {
    extern int value;
    int value; //! error
}
