// N3096 §§6.3.1.8, 6.6, 6.7.10. Assume 32-bit unsigned int.
const unsigned wrapped = 0u - 1u;
static int quotient = -23 / 4;
int residue = -23 % 4;
unsigned mixed = -2 / 2u;
static const unsigned long long wide = (1ULL << 40) | 9u;

int main(void) {
    if (wrapped != 4294967295u) return 1;
    if (quotient != -5 || residue != -3) return 2;
    if (mixed != 2147483647u) return 3;
    if (wide != 1099511627785ULL) return 4;
    return 0;
}
