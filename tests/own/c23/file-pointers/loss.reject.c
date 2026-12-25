// N3096 6.5.16.1. Assignment cannot discard the pointed-to qualifier.
const int *reader;
int *writer;
void copy(void) {
    writer = reader; //! error
}
