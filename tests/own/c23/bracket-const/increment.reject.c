// N3096 6.5.2.4 and 6.7.6.3. Increment would change the adjusted pointer.
int first(int values[const 2]) {
    return *values++; //! error
}
