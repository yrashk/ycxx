// N3096 6.2.1 and 6.2.4. Each declaration has its own persistent array.
static int visit(int inner) {
    static long values[2] = {4, 5};
    ++values[0];
    if (inner) {
        static long values[2] = {10, 20};
        values[1] += 3;
        if (values[0] != 10) return -1;
        return values[1];
    }
    return values[0] + values[1];
}

int main(void) {
    if (visit(1) != 23) return 1;
    if (visit(0) != 11) return 2;
    if (visit(1) != 26) return 3;
    return visit(0) != 13;
}
