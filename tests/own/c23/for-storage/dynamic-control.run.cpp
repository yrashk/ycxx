// [stmt.dcl], [stmt.for]. Only the first call initializes the loop variable.
static int visit(int seed) {
    for (static int i = seed; i < 10; ++i) {
        return i++;
    }
    return -1;
}

int main() {
    if (visit(7) != 7) return 1;
    return visit(2) != 8;
}
