// N3096 6.5.16. Applying const to an alias protects the leaf elements.
int change(void) {
    typedef int Grid[2][2];
    const Grid values = {{1}, {2}};
    values[1][0] = 3; //! error
    return values[1][0];
}
