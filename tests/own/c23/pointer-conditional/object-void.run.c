// N3096 6.3.2.3p1-2 and 6.5.15p7. The join is const void * in both orders.
static const short *choose(int pick, const int *p, void *q) {
    return pick ? p : q;
}

static const short *reverse(int pick, const int *p, void *q) {
    return pick ? q : p;
}

int main(void) {
    int a = 37;
    short b = 42;
    if (choose(0, &a, &b) != &b) return 1;
    if (reverse(1, &a, &b) != &b) return 2;
    if (choose(1, nullptr, &b) != nullptr) return 3;
    if (reverse(0, nullptr, &b) != nullptr) return 4;
    return 0;
}
