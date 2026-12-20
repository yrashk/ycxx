// N3096 6.5.3.4, 6.6 and 6.7.6.2. Use an array size to compute another bound.
static int count = sizeof(char[sizeof(int[3]) / sizeof(int) + 2]);

int main(void) {
    int row[sizeof(char[2 * 3])] = {};
    if (count != 5 || sizeof row != 6 * sizeof(int)) return 1;
    return sizeof(short[1 ? 4 : 7]) != 4 * sizeof(short);
}
