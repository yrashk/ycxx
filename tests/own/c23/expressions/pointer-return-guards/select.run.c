// N3096 §§6.5.3.3p5, 6.5.15, 6.8.4.1. Evaluate the condition once.
int calls;

const int *observe(const int *p) {
    calls++;
    return p;
}

int select_value(const int *p) {
    return observe(p) ? *p : -9;
}

int main(void) {
    int value = 37;
    if (select_value(0) != -9 || calls != 1) return 1;
    if (select_value(&value) != 37 || calls != 2) return 2;
    int empty = !observe(0);
    if (empty != 1 || calls != 3) return 3;
    if (observe(&value)) return calls != 4;
    return 4;
}
