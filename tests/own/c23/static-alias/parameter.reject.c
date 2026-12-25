// N3096 6.7.10. Static storage requires a constant initializer.
typedef int Pair[2];
int read(int seed) {
    static Pair values = {1, seed}; //! error:30
    return values[1];
}
