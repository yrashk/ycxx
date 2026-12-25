// WG14 N3096 §6.5.2.2p9, §6.5.5. Each multiplication uses the wide return type.
static unsigned long long factorial(unsigned n) {
    if (n == 0)
        return 1;
    return n * factorial(n - 1);
}

int main(void) {
    if (factorial(0) != 1 || factorial(1) != 1)
        return 1;
    if (factorial(5) != 120)
        return 2;
    if (factorial(20) != 2432902008176640000ULL)
        return 3;
    return 0;
}
