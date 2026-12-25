// N3096 6.7.10. The closing brace pads the remainder of the first plane.
int main(void) {
    int cube[2][2][2] = {{1, 2, 3}, 4, 5, 6};
    if (cube[0][1][0] != 3 || cube[0][1][1]) return 1;
    if (cube[1][0][0] != 4 || cube[1][0][1] != 5) return 2;
    return cube[1][1][0] != 6 || cube[1][1][1];
}
