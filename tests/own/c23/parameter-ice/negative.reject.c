// N3096 6.7.6.2. The selected constant bound is negative.
int inspect(int values[1 ? 2 - 3 : 4]) { //! error
    return values[0];
}
