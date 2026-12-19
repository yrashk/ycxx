// N3220 §§6.3.1.2, 6.5.5. Test all source bits before converting to bool.
typedef bool Flag;
typedef Flag Truth;

int check(unsigned long long n) {
    return (Truth)n;
}

int main(void) {
    if (check(1ULL << 40) != 1) return 1;
    if (check(256) != 1 || check(0) != 0) return 2;
    if ((const Flag)-2 != 1) return 3;
    return 0;
}
