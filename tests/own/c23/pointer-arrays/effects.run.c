// N3096 6.7.10. Each clause runs once, in either order.
static int *take(int *data, int *counter) {
    return data + (*counter)++;
}

int main(void) {
    int data[2] = {7, 23};
    int n = 0;
    int *items[3] = {[2] = take(data, &n), [0] = take(data, &n)};
    if (n != 2 || items[1]) return 1;
    if (items[0] == data && items[2] == data + 1) return 0;
    if (items[2] == data && items[0] == data + 1) return 0;
    return 2;
}
