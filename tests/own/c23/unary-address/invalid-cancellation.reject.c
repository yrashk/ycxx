// N3096 6.5.3.2p2-3. Cancellation still requires the operand of * to have pointer type.
int check(int value) {
    return &*value == 0; //! error
}
