// [dcl.init.aggr]. Spell out the selected cells and leave a partial tail.
int main() {
    int data[3][3] = {{}, {0, 4, 5}, {6, 7}};
    if (data[0][2] || data[1][0] || data[1][1] != 4 || data[1][2] != 5) return 1;
    return data[2][0] != 6 || data[2][1] != 7 || data[2][2];
}
