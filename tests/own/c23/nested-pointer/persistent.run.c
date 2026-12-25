// N3096 6.2.4. Only the saved pointer is static. Its target lives throughout main.
static int remember(int **input) {
    static int **saved;
    if (input) {
        if (saved != nullptr) return 1;
        saved = input;
        return 0;
    }
    if (!saved) return 2;
    **saved = 23;
    return 0;
}

int main(void) {
    int value = 7;
    int *p = &value;
    if (remember(&p)) return 1;
    if (remember(nullptr)) return 2;
    return value != 23;
}
