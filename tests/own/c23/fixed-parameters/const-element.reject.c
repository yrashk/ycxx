// N3220 6.7.7.4p6. Adjustment preserves the element qualifier.
void overwrite(const int values[4]) {
    values[0] = 1; //! error
}
