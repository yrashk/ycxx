// N3096 6.7.6.2. The element count fits 64-bit size_t but the byte size does not.
int data[(1ULL << 62) + 1]; //! error
