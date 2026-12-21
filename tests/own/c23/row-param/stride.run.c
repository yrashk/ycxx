// N3096 6.7.6.3. Adjustment of the outer dimension gives a pointer to a row.
int update(int a[][3]);

int update(int (*a)[3]) {
    if (sizeof *a != 3 * sizeof(int)) return -1;
    a = a + 1;
    (*a)[2] += 5;
    return a[0][0];
}

int main(void) {
    int data[2][3] = {{1, 2, 3}, {4, 5, 6}};
    if (update(data) != 4) return 1;
    return data[1][2] != 11 || data[0][2] != 3;
}
