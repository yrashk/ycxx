// N3096 6.2.1 and 6.6. The parameter hides the typedef in the inner bound.
typedef char T;
int read_cell(int T, int rows[][sizeof(T) == sizeof(int) ? 3 : 2]);

int read_cell(int T, int rows[2][3]) {
    return rows[1][T];
}

int main(void) {
    int data[2][3] = {{2}, {3, 5, 7}};
    if (sizeof(T) != 1) return 1;
    return read_cell(2, data) != 7;
}
