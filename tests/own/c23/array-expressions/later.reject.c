// N3096 6.2.1. The local name is outside its scope in the initializer.
void check(int n) {
    int row[2] = {n, later}; //! error:22
    int later = n + 1;
}
