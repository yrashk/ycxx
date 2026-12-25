// N3096 6.7.10. Each literal initializes a separate writable row.
int main(void) {
    char names[2][4] = {"abc", "de"};
    if (names[0][2] != 'c' || names[0][3] || names[1][2] || names[1][3]) return 1;
    names[1][0] = 'X';
    return names[0][0] != 'a' || names[1][0] != 'X' || names[1][1] != 'e';
}
