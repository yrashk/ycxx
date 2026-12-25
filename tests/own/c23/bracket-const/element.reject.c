// N3096 6.5.16 and 6.7.6.3. The first const still qualifies the elements.
void overwrite(const int values[const 2]) {
    values[0] = 3; //! error
}
