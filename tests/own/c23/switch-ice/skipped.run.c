// N3220 §§6.5.14–16, 6.6, 6.8.5.3. No division by zero is evaluated.
int lookup(int n) {
    switch (n) {
    case 0 && (1 / 0): return 11;
    case 2 || (1 / 0): return 12;
    case 1 ? 7 : 1 / 0: return 13;
    default: return 14;
    }
}

int main(void) {
    if (lookup(0) != 11 || lookup(1) != 12) return 1;
    if (lookup(7) != 13 || lookup(2) != 14) return 2;
    return 0;
}
