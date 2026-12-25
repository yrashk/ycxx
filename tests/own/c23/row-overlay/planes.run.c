// N3096 6.7.10. After the final scalar of one plane, resume in the next.
int main(void) {
    int cube[2][2][3] = {[0][1][1] = 5, 6, 7, [1][1] = {8, 9}};
    if (cube[0][1][0] || cube[0][1][1] != 5 || cube[0][1][2] != 6) return 1;
    if (cube[1][0][0] != 7 || cube[1][0][1]) return 2;
    return cube[1][1][0] != 8 || cube[1][1][1] != 9 || cube[1][1][2];
}
