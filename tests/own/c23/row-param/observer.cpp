// [dcl.link] and [dcl.fct]. Only the outer dimension adjusts.
extern "C" int combine(int rows[][3]);

int main() {
    int data[2][3] = {{1, 2, 3}, {4, 5, 6}};
    if (combine(data) != 4) return 1;
    return data[1][1] != 8 || data[0][2] != 3;
}
