// N3096 §§6.5.3.4p1, 6.9.2p2. The array remains incomplete at this use.
int rows[];
int size(void) {
    return sizeof rows; //! error@4:19
}
