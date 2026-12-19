// N3220 §§6.3.1.3, 6.5.5. Assume eight-bit bytes.
typedef unsigned char Byte;
typedef Byte Octet;

int main(void) {
    int n = 255;
    if ((Octet)n + 2 != 257) return 1;
    if ((Octet)(n + 2) != 1) return 2;
    if ((int)(Octet)-n != 1) return 3;
    if ((Octet)n << 1 != 510) return 4;
    return 0;
}
