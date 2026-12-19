// N3096 6.5.3.4 and 6.7.6.2. The count fits size_t but the byte size overflows it.
void check(void) {
    long long values[(1ULL << 62) + 1]; //! error
}
