// N3096 6.5.3.4 and 6.7.7. An array type name retains every dimension.
int main(void) {
    if (sizeof(int[3]) != 3 * sizeof(int)) return 1;
    if (sizeof(const short[2][5]) != 10 * sizeof(short)) return 2;
    return sizeof(unsigned long[2][3][4]) != 24 * sizeof(unsigned long);
}
