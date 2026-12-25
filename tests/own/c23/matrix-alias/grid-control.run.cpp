// [dcl.typedef] and [dcl.init.aggr]. Check partial rows and mutation.
typedef int Grid[2][2];
Grid data = {{1}, {2}};

int main() {
    if (data[0][1] || data[1][1]) return 1;
    data[0][1] = 3;
    return data[0][1] != 3 || data[1][0] != 2;
}
