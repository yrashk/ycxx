// [dcl.init.aggr]. Read the zero-filled tail and mutate the second row.
static int data[2][3] = {{2}, {3, 5, 7}};

int main() {
    if (data[0][2] || data[1][0] != 3) return 1;
    data[1][2] = 11;
    return data[1][2] != 11 || data[0][2];
}
