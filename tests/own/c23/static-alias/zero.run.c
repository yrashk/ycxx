// N3096 6.2.4 and 6.7.10. Both initial states persist until a write.
typedef unsigned short Row[3];

static int visit(int later) {
    static Row first;
    static Row second = {};
    if (first[0] || first[2] || second[0] || second[1]) return 1;
    if (later) return first[1] != 512 || second[2] != 23;
    if (first[1] || second[2]) return 2;
    first[1] = 512;
    second[2] = 23;
    return 0;
}

int main(void) {
    if (visit(0)) return 1;
    return visit(1);
}
