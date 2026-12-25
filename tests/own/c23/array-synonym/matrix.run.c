// N3096 6.7.8. A second name preserves both dimensions and row stride.
typedef int Grid[2][3];
typedef Grid Table;

int main(void) {
    Table data = {{2, 3}, {5, 7, 11}};
    if (sizeof(Table) != 6 * sizeof(int) || sizeof data[0] != 3 * sizeof(int)) return 1;
    data[0][2] = data[1][1];
    return data[0][2] != 7 || data[1][0] != 5;
}
