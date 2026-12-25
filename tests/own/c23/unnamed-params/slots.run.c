// N3096 6.9.1p7,9-11. Unnamed parameters still occupy their argument positions.
// PEER: caller.cpp
int inspect(int a, int *b, int c, const int *d, int e, int f,
            int *g, int h, int i, int *j);

int inspect(int, int *out, int, const int *input, int, int sixth,
            int *, int eighth, int, int *last) {
    if (*input != 13 || sixth != 17 || eighth != 23) return 1;
    *out = sixth + eighth;
    *last = *input + 1;
    return 0;
}
