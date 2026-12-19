// N3096 6.7.10. An ordinary string cannot initialize a short array.
int check(void) {
    short row[3] = "ab"; //! error
    return row[0];
}
