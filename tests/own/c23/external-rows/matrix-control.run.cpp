// [dcl.init.aggr] and [basic.link]. Use the declared shape and update a row.
extern int table[2][3];
int table[2][3] = {{4}, {5, 6, 7}};

int main() {
    if (table[0][1] || table[1][2] != 7) return 1;
    table[0][2] = 3;
    return table[0][2] != 3 || table[1][0] != 5;
}
