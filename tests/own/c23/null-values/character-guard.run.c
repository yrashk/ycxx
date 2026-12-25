// N3220 6.5.10p4-6. An empty string still denotes an array with a terminator.
static int inspect(const char *p) {
    if (nullptr == p)
        return 11;
    if (0 != p)
        return p[0];
    return 42;
}

int main(void) {
    if (inspect(0) != 11)
        return 1;
    if (inspect("") != 0)
        return 2;
    if (inspect("A") != 'A')
        return 3;
    return 0;
}
