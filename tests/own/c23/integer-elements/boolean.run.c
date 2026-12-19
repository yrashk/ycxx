// N3220 6.3.1.2, 6.5.17.2 and 6.7.11. Test for zero before narrowing.
static bool set(bool *p, long long value) {
    return (*p = value);
}

int main(void) {
    bool flags[3] = {256, 0};
    if (sizeof flags != 3 || flags[0] != 1 || flags[1] != 0 || flags[2] != 0)
        return 1;
    if (set(flags + 1, 4294967296LL) != 1 || flags[1] != 1)
        return 2;
    if (set(flags, 0) != 0 || flags[0] != 0)
        return 3;
    if (flags[1] != 1 || flags[2] != 0)
        return 4;
    return 0;
}
