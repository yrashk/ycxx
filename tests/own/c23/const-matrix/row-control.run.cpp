// [dcl.init.aggr] and [conv.array]. Read the partially initialized const rows.
static int inspect(const int rows[][3]) {
    if (rows[0][2] || rows[1][1]) return 1;
    return rows[2][0] != 3 || rows[2][2] != 7;
}

int main() {
    const int rows[3][3] = {{2}, {}, {3, 5, 7}};
    return inspect(rows);
}
