// N3096 6.7.6.2p1. The signed bound is negative even though its low word is 1.
unsigned int data[1LL - 4294967296LL]; //! error
