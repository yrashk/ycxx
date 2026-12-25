// N3096 6.2.1 and 6.5.3.2. Taking the address does not read the value.
static int present(int *p) {
    return p != nullptr;
}

int main(void) {
    int x = present(&x);
    return x != 1;
}
