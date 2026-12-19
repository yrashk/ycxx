// N3096 6.2.1, 6.2.4p3, 6.6 and 6.7.10. Both type names refer to the inner T.
typedef int T;

static int next(void) {
    typedef unsigned char T;
    static int count = sizeof(T) + (T)296;
    return count++;
}

int main(void) {
    if (next() != 41) return 1;
    if (next() != 42) return 2;
    return 0;
}
