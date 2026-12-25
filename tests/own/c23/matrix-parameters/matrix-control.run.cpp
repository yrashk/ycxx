// [dcl.fct]. Adjustment retains the complete row type.
int last(const int rows[][3]);

int last(const int rows[2][3]) {
    if (sizeof *rows != 3 * sizeof(int)) return -1;
    return rows[1][2];
}

int main() {
    int data[2][3] = {{2}, {3, 5, 7}};
    return last(data) != 7;
}
