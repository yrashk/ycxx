// N3096 6.7.3 and 6.5.16. Extending the type preserves const elements.
int change(void) {
    typedef const int Row[2];
    Row data[2] = {{1}, {2}};
    data[1][1] = 3; //! error
    return data[1][1];
}
