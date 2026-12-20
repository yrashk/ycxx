// N3096 6.5.3.4 and 6.6. No increment, division or comma is evaluated.
int main(void) {
    int counter = 1;
    int *p = sizeof(++counter) - sizeof(int);
    if (p != nullptr || counter != 1) return 1;
    p = &counter;
    p = 0 && (1 / 0);
    if (p != nullptr) return 2;
    p = &counter;
    p = 1 ? 0 : (1, 2);
    return p != nullptr;
}
