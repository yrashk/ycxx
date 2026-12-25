// WG14 N3096 6.4.5, 6.5.6, 7.26.6.4. Count bytes before the first null.
static unsigned byte_count(const char *text) {
    const char *end = text;
    while (*end != '\0')
        ++end;
    return (unsigned)(end - text);
}

int main(void) {
    if (byte_count("") != 0)
        return 1;
    if (byte_count("x") != 1)
        return 2;
    if (byte_count("a\nb" "cd") != 5)
        return 3;

    char parts[] = "ab\0cde";
    if (byte_count(parts) != 2)
        return 4;
    if (byte_count(parts + 3) != 3)
        return 5;
    parts[2] = '-';
    if (byte_count(parts) != 6)
        return 6;
    return 0;
}
