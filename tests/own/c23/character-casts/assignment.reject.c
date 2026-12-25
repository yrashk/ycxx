// N3096 6.5.16.1. The character access rule does not supply an implicit conversion.
void change(int *p) {
    unsigned char *bytes;
    bytes = p; //! error
}
