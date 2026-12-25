// PEER: consumer.cpp
// N3096 6.9.1p12. A separate caller observes the write and ignores the result.
int change(int *p) {
    *p += 7;
}

int observe(int *p);

int main(void) {
    int n = 5;
    if (observe(&n) != 12) return 1;
    return n != 12;
}
