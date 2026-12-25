// N3220 6.7.7.4p6. Without static the bound imposes no minimum argument size.
typedef int Item;
void copy(const int *src, int *dst);

void copy(const Item src[5], Item dst[3]) {
    dst[0] = src[0];
    ++dst;
    dst[0] = src[1];
}

int main(void) {
    int input[2] = {17, 29};
    int output[2] = {};
    copy(input, output);
    return output[0] != 17 || output[1] != 29;
}
