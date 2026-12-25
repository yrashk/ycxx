// N3096 6.7.10p5. An argument cannot initialize a static array element.
int read(int seed) {
    static int row[2] = {1, seed}; //! error:29
    return row[1];
}
