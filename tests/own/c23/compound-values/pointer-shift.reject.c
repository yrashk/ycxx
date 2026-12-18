// N3096 §6.5.16.2p2. A shift requires integer operands.
void shift(int *p) {
    p <<= 1; //! error@3:7
}
