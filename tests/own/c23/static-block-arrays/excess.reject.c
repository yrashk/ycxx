// N3096 6.7.10p3. The second value has no corresponding element.
int read(void) {
    static bool row[1] = {0, 1}; //! error:30
    return row[0];
}
