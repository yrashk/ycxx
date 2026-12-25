// N3096 6.2.1. A later declarator is still outside its scope.
int present(int *p);
int check(void) {
    int x = present(&y), y = 3; //! error:22
    return x;
}
