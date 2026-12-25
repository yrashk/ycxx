// N3220 6.7.3.1. A type cannot be both signed and unsigned.
int invalid(void) {
    return sizeof(signed unsigned int); //! error
}
