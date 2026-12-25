// N3096 6.7.6.2. On native targets the byte count exceeds the range of size_t.
int inspect(int values[1ULL << 63]); //! error
