// N3220 6.2.5p11, 6.5.3.2p2, 6.5.3.5, 6.5.4.1 and 6.7.11p11.
static void adjust(unsigned *out, const unsigned *in) {
    int i = 1;
    out[0]--;
    i[out] = in[0];
    ++out[i];
    out[2] = in[1];
    --out[2];
    out[3]++;
}

int main(void) {
    unsigned input[] = {6u, 12u};
    unsigned result[4] = {};
    adjust(result, input);
    if (result[0] != 0u - 1u)
        return 1;
    if (result[1] != 7u)
        return 2;
    if (result[2] != 11u)
        return 3;
    if (result[3] != 1u)
        return 4;
    return 0;
}
