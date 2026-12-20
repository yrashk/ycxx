// N3096 6.7.10. Each index advances once. The destination index is constant.
int main(void) {
    int source[] = {11, 22, 33};
    int i = 0;
    int j = 1;
    int data[] = {[2] = source[i++], [0] = source[++j]};
    if (i != 1 || j != 2) return 1;
    if (sizeof data != 3 * sizeof(int)) return 2;
    return data[0] != 33 || data[1] || data[2] != 11;
}
