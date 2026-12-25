// N3220 6.7.11p15,22. A bound of three leaves no space for the terminator.
static int inspect(char *start) {
    const char *p = start;
    p += 2;
    if (*p != 'z')
        return 1;
    if (*start != 'x')
        return 2;
    return 0;
}

int main(void) {
    char exact[3] = "xyz";
    char padded[5] = "xy";
    if (inspect(exact) != 0)
        return 1;
    if (padded[2] != 0)
        return 2;
    padded[2] = exact[2];
    if (inspect(padded) != 0)
        return 3;
    if (padded[4] != 0)
        return 4;
    return 0;
}
