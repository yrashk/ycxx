// N3096 6.5.16. The array elements remain const after initialization.
const char names[2][4] = {"abc", "de"};
void change(void) {
    names[1][0] = 'X'; //! error
}
