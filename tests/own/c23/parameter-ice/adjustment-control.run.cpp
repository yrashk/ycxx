// [dcl.fct]. A fixed array parameter adjusts to a pointer.
int last(const int *p);

int last(const int p[1 + 2]) {
    return p[2];
}

int main() {
    int data[3] = {1, 2, 7};
    return last(data) != 7;
}
