// [basic.scope.pdecl]. Pass the address without inspecting the stored value.
static int present(const int *p) {
    return p != nullptr;
}

int main() {
    int x = present(&x);
    return x != 1;
}
