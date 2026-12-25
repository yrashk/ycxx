// N3096 6.5.3.4. Fixed dimensions make both sizeof operands unevaluated.
int main(void) {
    int m[2][1 + 2];
    int i = 0;
    int j = 1;
    if (sizeof m[i++] != 3 * sizeof(int)) return 1;
    if (sizeof m[i++][j++] != sizeof(int)) return 2;
    if (i != 0 || j != 1) return 3;
    m[i++][j++] = 31;
    if (i != 1 || j != 2) return 4;
    return m[0][1] != 31;
}
