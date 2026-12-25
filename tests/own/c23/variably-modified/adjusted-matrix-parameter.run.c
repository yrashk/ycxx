static int total(int rows, int columns, const int matrix[*][*]);

static int total(int rows, int columns, const int matrix[const static rows][columns]) {
    if (sizeof matrix[0] != (unsigned)columns * sizeof matrix[0][0])
        return -1;

    int result = 0;
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column)
            result += matrix[row][column];
    return result;
}

int main(void) {
    const int tall[3][2] = {{2, 3}, {5, 7}, {11, 13}};
    const int wide[2][3] = {{17, 19, 23}, {29, 31, 37}};
    if (total(3, 2, tall) != 41)
        return 1;
    if (total(2, 3, wide) != 156)
        return 2;
    return 0;
}
