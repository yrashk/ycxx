// N3096 6.5.16 and 6.7.6.3. Compatible declarations can differ in pointer qualification.
void reset(int *values, int *other);

void reset(int values[const], int *other) {
    values = other; //! error
}
