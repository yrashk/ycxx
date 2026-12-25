// N3096 6.2.7 and 6.7.8. Repeated declarations agree on each dimension.
typedef int Grid[2][3];
typedef int Grid[1 + 1][3];
extern int matrix[2][3];
Grid matrix = {{1, 2}, {4, 5, 6}};
extern Grid matrix;

int main(void) {
    matrix[0][2] = 7;
    return matrix[0][2] != 7 || matrix[1][0] != 4;
}
