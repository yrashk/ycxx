// N3096 6.7.6.2. Only array parameters can have qualifiers inside brackets.
int check(void) {
    int values[const 2] = {1, 2}; //! error
    return values[0];
}
