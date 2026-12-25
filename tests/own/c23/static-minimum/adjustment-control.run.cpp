// [dcl.fct]. The bound in an ordinary C++ parameter adjusts away.
int sum(const int *a);

int sum(const int a[3]) {
    return a[0] + a[1] + a[2];
}

int main() {
    int a[3] = {3, 5, 7};
    return sum(a) != 15;
}
