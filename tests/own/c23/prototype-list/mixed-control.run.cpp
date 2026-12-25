// [dcl.decl] and [dcl.fct]. Pointer and scalar results share a declaration.
int base = 6, *cell(), twice(int n);

int main() {
    *cell() = twice(base);
    return base != 12;
}

int *cell() { return &base; }
int twice(int n) { return 2 * n; }
