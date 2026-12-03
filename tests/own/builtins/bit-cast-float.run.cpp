// [bit.cast]: native moves between the floating and general register files.
volatile double source_double = -1.5;
volatile unsigned int source_bits = 0x40490fdbu;

int main() {
    double d = source_double;
    unsigned long long bits = __builtin_bit_cast(unsigned long long, d);
    if (bits != 0xbff8000000000000ULL) return 1;
    if (__builtin_bit_cast(double, bits ^ (1ULL << 63)) != 1.5) return 2;
    unsigned int f_bits = source_bits;
    float f = __builtin_bit_cast(float, f_bits);
    if (f < 3.14159f || f > 3.14160f) return 3;
    return __builtin_bit_cast(unsigned int, f) == 0x40490fdbu ? 0 : 4;
}
