// N3220 §§6.5.5, 6.7.8–9. Assume 16-bit shorts. Observe the result before promotion.
typedef unsigned short Unit;
typedef const Unit Token;
typedef Token Code;

int main(void) {
    int n = -1;
    if ((const unsigned short)n != 65535) return 1;
    if ((Code)n != (const Unit)n) return 2;
    if (!_Generic((Code)n, unsigned short: 1, default: 0)) return 3;
    if ((Unit const)(n + 2) != 1) return 4;
    return 0;
}
