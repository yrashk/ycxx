// N3220 §§6.6, 6.7.11p7,18. The unselected arm is never evaluated.
int main(void) {
    int data[7] = {[1 ? 2 : 1 / 0] = 9, [1 + 2 * 2] = 17, 18};
    if (data[2] != 9 || data[3] != 0 || data[4] != 0) return 1;
    if (data[5] != 17 || data[6] != 18) return 2;
    return 0;
}
