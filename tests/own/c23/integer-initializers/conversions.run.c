// N3096 §§6.3.1.2–3, 6.7.10. Assume 8-bit bytes and 16-bit shorts.
static unsigned char byte = -1;
const unsigned short mask = -2;
signed char delta = -7 * 9;
static const bool high = 256u;
bool clear = 12 % 3;
bool negative = -4;

int main(void) {
    if (byte != 255 || mask != 65534) return 1;
    if (delta != -63) return 2;
    if (high != 1 || clear != 0 || negative != 1) return 3;
    byte = 15;
    if (byte != 15) return 4;
    return 0;
}
