// N3096 6.5.16. The declaration makes the elements const.
void check(void) {
    const unsigned char row[] = "xy";
    row[0] = 'a'; //! error
}
