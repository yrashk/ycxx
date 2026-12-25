// N3096 6.7.3. A pointer to a const row cannot initialize an unqualified void pointer.
void check(void) {
    const int m[2][2] = {{1}, {2}};
    void *p = &m[0]; //! error
}
