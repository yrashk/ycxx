// N3096 §6.8.5. Each loop uses a pointer directly as its condition.
int count(int *input) {
    int total = 0;
    int *p = input;
    while (p) {
        total = total + 1;
        p = 0;
    }
    for (p = input; p; p = 0) {
        total = total + 2;
    }
    p = input;
    do {
        total = total + 4;
        if (total >= 8) p = 0;
    } while (p);
    return total;
}

int main(void) {
    int zero = 0;
    if (count(0) != 4) return 1;
    if (count(&zero) != 11) return 2;
    return 0;
}
