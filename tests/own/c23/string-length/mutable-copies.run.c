// N3220 6.4.5, 6.7.11p15, 6.5.4.2 and 6.5.7p10.
static int length(const char *start) {
    const char *p = start;
    while (*p != 0)
        ++p;
    return (int)(p - start);
}

int main(void) {
    char first[] = "a\0bc";
    char second[] = "a\0bc";
    if (length(first) != 1)
        return 1;
    first[1] = 'x';
    if (length(first) != 4)
        return 2;
    if (length(second) != 1)
        return 3;
    if (second[2] != 'b')
        return 4;
    if (length("") != 0)
        return 5;
    return 0;
}
