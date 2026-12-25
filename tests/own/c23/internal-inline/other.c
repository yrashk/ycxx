// These external definitions must coexist with the caller's internal functions.
int plain(int x) {
    return x - 1;
}

int explicit_storage(int x) {
    return x * 2;
}

int other(void) {
    return plain(8) + explicit_storage(5);
}
