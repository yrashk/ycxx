// N3096 6.5.16.1. The bool exception does not apply to unsigned char.
void store(void *p) {
    unsigned char byte = 0;
    byte = p; //! error
}
