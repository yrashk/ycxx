// N3096 6.7.6.2-3. Only the outer bound disappears from a three-dimensional type.
int select_cell(int data[2][2][3]);

int select_cell(int data[][2][3]) {
    if (sizeof data[0] != 6 * sizeof(int)) return -1;
    return data[1][0][2];
}

int main(void) {
    int a[2][2][3] = {{{1}, {2}}, {{3, 5, 7}, {11}}};
    return select_cell(a) != 7;
}
