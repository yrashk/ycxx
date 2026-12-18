// N3220 6.8.5.2, 6.8.6.4 and 6.8.7.5. The false path reaches the final return.
static int first(const char *text, int enabled) {
    if (enabled) {
        for (;;) {
            unsigned char byte = text[0];
            return byte;
        }
    }
    return -1;
}

int main(void) {
    if (first("\x80", 0) != -1)
        return 1;
    if (first("\x80", 1) != 128)
        return 2;
    return 0;
}
