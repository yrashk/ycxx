// N3220 6.5.3.2p2, 6.5.3.3p4, 6.5.17.2 and 6.7.11p11.
static void copy_pair(int *out, const int *in) {
    int i = 1;
    out[0] = in[2];
    i[out] = i[in] + 3;
}

int main(void) {
    int input[] = {4, 8, 5};
    int result[3] = {};
    copy_pair(result, input);
    if (result[0] != 5)
        return 1;
    if (result[1] != 11)
        return 2;
    if (result[2] != 0)
        return 3;
    return 0;
}
