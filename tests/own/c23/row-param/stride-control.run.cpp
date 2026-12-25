// [dcl.fct]. Adjusted and explicit pointer parameters agree.
int edit(int a[][3]);
int edit(int (*a)[3]) {
    a[1][0] = 7;
    return a[0][2];
}
int main() {
    int data[2][3] = {{1, 2, 3}, {4}};
    return edit(data) != 3 || data[1][0] != 7;
}
