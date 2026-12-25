// N3096 6.7p3. Repeating a qualified alias preserves the qualification.
int read_value(void) {
    typedef const int Value;
    typedef Value Stored;
    typedef const int Stored;
    Stored result = 17;
    return result;
}
