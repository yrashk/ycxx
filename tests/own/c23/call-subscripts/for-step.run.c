// N3096 6.5.17 and 6.8.5.3. Each comma sequences the next update.
static int *row(int *p) {
    return p;
}

int main(void) {
    int data[] = {2, 3, 4};
    for (int i = 0; i < 3; row(data)[i] *= 2, row(data)[i]++, ++i) {
        row(data)[i] += 1;
    }
    if (data[0] != 7 || data[1] != 9 || data[2] != 11) return 1;
    row(data)[0] = 13, row(data)[1] = data[0], row(data)[2] -= data[1];
    return data[0] != 13 || data[1] != 13 || data[2] != -2;
}
