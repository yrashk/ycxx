// N3096 6.5.3.2p3. The paired operators do not access an object at the null address.
int main(void) {
    int **p = nullptr;
    if (&*p != nullptr || sizeof *p != sizeof(int *)) return 1;
    int *slot = nullptr;
    int **q = &slot;
    if (&*q != q || *q != nullptr) return 2;
    int **chosen = q ? q : nullptr;
    if (chosen != q) return 3;
    p = (int **)0;
    return p != nullptr;
}
