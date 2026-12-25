// N3096 6.7.6.3. The adjusted pointer object retains bracket const in the function.
void check(int values[const 1 + 2]) {
    ++values; //! error
}
