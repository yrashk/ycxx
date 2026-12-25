// N3096 6.2.7 and 6.9.2. All declarations describe one fixed matrix.
extern int table[3][1 + 1];
int table[3][2];
int table[3][2] = {{1, 2}, {}, {5}};
extern int table[3][2];

int main(void) {
    if (sizeof table != 6 * sizeof(int) || sizeof table[1] != 2 * sizeof(int)) return 1;
    if (table[0][1] != 2 || table[1][0] || table[1][1]) return 2;
    table[1][1] = 7;
    return table[1][1] != 7 || table[2][0] != 5 || table[2][1];
}
