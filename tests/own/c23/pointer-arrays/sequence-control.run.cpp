// [dcl.init.list]. C++ evaluates the calls in source order.
static int *take(int *data, int *counter) {
    return data + (*counter)++;
}

int main() {
    int data[2] = {7, 23};
    int n = 0;
    int *items[] = {take(data, &n), take(data, &n)};
    return n != 2 || items[0] != data || items[1] != data + 1;
}
