// N3096 6.7.8 and 6.7.10. Each declarator defines a complete writable array.
typedef int Row[2];
Row first = {1, 2}, second = {7}, last = {};

int main(void) {
    if (sizeof first != sizeof(Row) || sizeof last != 2 * sizeof(int)) return 1;
    if (first[0] != 1 || first[1] != 2 || second[0] != 7 || second[1]) return 2;
    if (last[0] || last[1]) return 3;
    first[1] = 5;
    second[1] = -3;
    last[1] = 9;
    return first[1] != 5 || second[1] != -3 || last[1] != 9;
}
