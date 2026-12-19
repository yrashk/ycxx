// N3220 §6.7.11p18,23. The positional entry at index 5 sets the extent.
int main(void) {
    int data[] = {[4] = 14, 15, [0] = 10, 11,};
    if (sizeof data != 6 * sizeof(int)) return 1;
    if (data[0] != 10 || data[1] != 11) return 2;
    if (data[2] != 0 || data[3] != 0) return 3;
    if (data[4] != 14 || data[5] != 15) return 4;
    return 0;
}
