// N3220 6.7.1 and 6.7.7.4. Names in one nested prototype must be distinct.
int apply(int (*fn)(int x, int x), int value) { //! error:32
    return fn(value, value);
}
