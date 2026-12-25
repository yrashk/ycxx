// [basic.scope.pdecl]. The second declarator has no effect on the first.
int present(int *p);
int check() {
    int x = present(&y), y = 3; //! error
    return x;
}
