// [dcl.typedef] and [dcl.array]. The new bound counts rows.
typedef int Row[2];
typedef Row Grid[3];

int main() {
    Grid data = {{1}, {2, 3}, {4}};
    return sizeof data != 3 * sizeof(Row) || data[1][1] != 3 || data[2][1];
}
