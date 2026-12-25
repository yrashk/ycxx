// N3096 6.7.10. The extern declaration remains at block scope inside a for loop.
int index_value;
void check(void) {
    for (extern int index_value = 0; index_value < 2; ++index_value) {} //! error
}
