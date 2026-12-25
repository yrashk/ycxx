// [dcl.typedef] and [dcl.fct]. Both spellings identify the same function.
typedef int Row[2];
typedef int (*View)[2];
int update(View p);
int update(Row *p) {
    p[1][0] = 8;
    return p[0][1];
}

int main() {
    int data[2][2] = {{2, 3}, {5, 7}};
    if (update(data) != 3) return 1;
    return data[1][0] != 8;
}
