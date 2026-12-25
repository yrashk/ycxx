// N3096 6.7.3p10 and 6.7.6.3p6. Const qualifies the elements. Both pointers can advance.
typedef int Row[3];
void copy(const int *src, int *dst);

void copy(const Row src, Row dst) {
    dst[0] = src[0];
    ++src;
    ++dst;
    *dst = *src;
}

int main(void) {
    const int input[] = {17, 25, 31};
    int output[3] = {};
    copy(input, output);
    if (output[0] != 17 || output[1] != 25) return 1;
    return output[2] != 0;
}
