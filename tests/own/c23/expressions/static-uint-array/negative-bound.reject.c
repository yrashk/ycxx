// N3096 §6.7.6.2p1. A constant bound must be positive.
void invalid(void) {
    static const unsigned int table[-1] = {1}; //! error
}
