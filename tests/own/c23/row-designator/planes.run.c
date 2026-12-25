// N3096 6.7.10. Each designator selects a subobject of its enclosing list.
int main(void) {
    int cube[3][2][3] = {[1] = {[1] = {[2] = 9}}, {{7}}};
    if (cube[0][1][2] || cube[1][0][2] || cube[1][1][1]) return 1;
    return cube[1][1][2] != 9 || cube[2][0][0] != 7 || cube[2][0][1];
}
