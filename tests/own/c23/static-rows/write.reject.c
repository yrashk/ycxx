// N3096 6.5.16 and 6.7.3. Subscripting preserves the leaf qualifier.
void check(void) {
    static const short rows[2][3] = {{1}, {2}};
    rows[1][2] = 5; //! error
}
