// N3096 6.7.8. A new typedef adds an outer bound to a complete row.
typedef int Row[3];
typedef Row Grid[2];
typedef int Grid[2][3];

int main(void) {
    Grid data = {{2, 3, 5}, {7, 11, 13}};
    if (sizeof(Grid) != 2 * sizeof(Row)) return 1;
    return data[0][2] != 5 || data[1][0] != 7;
}
