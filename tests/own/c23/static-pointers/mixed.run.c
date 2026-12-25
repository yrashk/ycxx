// N3096 6.2.4 and 6.7.10. The pointee and both pointers outlive the first call.
static int visit(int later) {
    static int *first, value, *second = {};
    if (later) {
        if (first != &value || second != first) return 1;
        *second = 31;
        return *first != 31;
    }
    if (first || second || value) return 2;
    first = &value;
    *first = 17;
    second = first;
    return value != 17;
}

int main(void) {
    if (visit(0)) return 1;
    return visit(1);
}
