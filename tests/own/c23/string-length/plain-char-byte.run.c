// N3220 6.4.4.5, 6.4.5 and 6.7.11p15. The same escape has the target's plain char value.
static int read_byte(const char *start) {
    const char *p = start;
    ++p;
    return *p;
}

int main(void) {
    char bytes[] = "x\xff";
    if (read_byte(bytes) != '\xff')
        return 1;
    return 0;
}
