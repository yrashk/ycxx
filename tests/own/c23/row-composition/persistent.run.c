// N3096 6.2.4 and 6.7.8. A local typedef supplies the static matrix shape.
static int step(void) {
    typedef int Pair[2];
    typedef Pair Grid[3];
    static Grid data = {{1, 2}, {3}, {4}};
    data[1][1] += data[2][0];
    return data[1][1];
}

int main(void) {
    if (step() != 4) return 1;
    return step() != 8;
}
