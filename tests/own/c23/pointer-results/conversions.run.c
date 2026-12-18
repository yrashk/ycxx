// N3096 §§6.3.2.3, 6.8.6.4p3. Return conversions include null constants
// and conversions between object pointers and void pointers.
int *missing(void) {
    return 0;
}

void *erase(int *p) {
    return p;
}

const int *recover(void *p) {
    return p;
}

int main(void) {
    int value = 19;
    if (missing() != 0) return 1;
    if (recover(erase(&value)) != &value) return 2;
    if (erase(missing()) != 0) return 3;
    return 0;
}
