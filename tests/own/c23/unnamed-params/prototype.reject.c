// N3096 6.2.1p4. The prototype name expired at the end of its declarator.
int read_value(int earlier);
int read_value(int) {
    return earlier; //! error:12
}
