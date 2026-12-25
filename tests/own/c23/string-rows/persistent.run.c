// N3096 6.2.4 and 6.7.10. Update a padded byte in a designated static row.
static int step(void) {
    static char tags[4][3] = {[1] = "xy", "z"};
    if (tags[0][0] || tags[1][1] != 'y' || tags[2][0] != 'z' || tags[3][0]) return -1;
    return ++tags[2][2];
}

int main(void) {
    if (step() != 1) return 1;
    return step() != 2;
}
