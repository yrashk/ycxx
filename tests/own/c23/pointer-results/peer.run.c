// PEER: relay.cpp
// N3096 §6.8.6.4p3. Check identity across both ABI boundaries.
int *relay(int *p);

int *from_c(int *p) {
    return p;
}

int main(void) {
    int value = 27;
    int *p = relay(&value);
    if (p != &value) return 1;
    if (value != 28) return 2;
    *p = 10;
    if (value != 10) return 3;
    return 0;
}
