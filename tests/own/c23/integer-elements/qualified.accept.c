// N3220 6.3.2.1 and 6.5.3.3. Array conversion and adding const at a call.
static long long read_value(const long long *p) {
    return p[0];
}

long long inspect(void) {
    long long values[] = {42};
    return read_value(values);
}
