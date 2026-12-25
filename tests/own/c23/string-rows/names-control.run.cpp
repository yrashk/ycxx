// [dcl.init.string]. Both rows have room for their terminators.
int main() {
    char names[2][4] = {"abc", "de"};
    if (names[0][2] != 'c' || names[0][3]) return 1;
    return names[1][1] != 'e' || names[1][2] || names[1][3];
}
