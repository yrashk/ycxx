// N3220 6.2.5 and 6.5.3.3. Equal size does not make the ranks compatible.
static long long read_value(const long long *p) {
    return p[0];
}

long long inspect(void) {
    long values[] = {42};
    return read_value(values); //! error
}
