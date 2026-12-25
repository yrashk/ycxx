// N3096 6.7.10. Fill the rest of the selected row, then start the next.
const int data[3][3] = {[1][1] = 4, 5, 6, 7};

int main(void) {
    if (data[0][2] || data[1][0] || data[1][1] != 4 || data[1][2] != 5) return 1;
    return data[2][0] != 6 || data[2][1] != 7 || data[2][2];
}
