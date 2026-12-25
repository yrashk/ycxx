// N3220 6.5.18p2-3. The comma between arguments belongs to the call.
static void append(int *out, int digit) {
    out[0] = out[0] * 10 + digit;
}

int main(void) {
    int result[] = {0};
    int i = 1;
    while (i < 5)
        append(result, i), ++i, append(result, i), i += 1;
    if (result[0] != 1234)
        return 1;
    return 0;
}
