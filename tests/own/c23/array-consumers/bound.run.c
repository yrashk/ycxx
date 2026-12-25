// N3096 6.5.3.4 and 6.7.6.2. The entire array contributes to the next bound.
typedef unsigned short Triple[3];
typedef unsigned char Bytes[sizeof(Triple) + 1];

int main(void) {
    if (sizeof(Triple) != 3 * sizeof(unsigned short)) return 1;
    if (sizeof(Bytes) != 7) return 2;
    return 0;
}
