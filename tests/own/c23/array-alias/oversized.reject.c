// N3096 6.5.3.4 and 6.7.6.2. The count fits 64-bit size_t but the size does not.
typedef long long Huge[0x4000000000000000ULL]; //! error
