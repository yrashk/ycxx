// N3096 6.2.7, 6.5.2.2 and 6.7.6.3. Top-level parameter const does not affect compatibility.
// PEER: caller.run.c
// EXIT: 0
typedef int (*Step)(int);
struct Table {
    int bias;
    Step step;
    int tail;
};

int apply(const struct Table *p, int n) {
    int value = p->step(n);
    return value + p->bias - p->tail;
}

int adjust(int n) {
    return n - 19;
}

void replace(struct Table *p) {
    p->step = adjust;
}
