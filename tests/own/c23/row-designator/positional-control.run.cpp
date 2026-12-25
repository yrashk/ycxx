// [dcl.init.aggr]. Explicit empty and partial rows give the same layout.
int main() {
    int table[3][2] = {{}, {0, 4}, {6}};
    if (table[0][0] || table[0][1] || table[1][0]) return 1;
    return table[1][1] != 4 || table[2][0] != 6 || table[2][1];
}
