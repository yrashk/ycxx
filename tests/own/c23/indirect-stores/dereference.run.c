// N3096 6.5.3.2p4 and 6.5.16.1. A const pointer still designates a modifiable int.
static int write_value(int *const p) {
    *p = 11;
    (*p) = *p + 7;
    return ((*p)) = *p - 3;
}

int main(void) {
    int value = 0;
    int result = write_value(&value);
    if (result != 15)
        return 1;
    if (value != 15)
        return 2;
    return 0;
}
