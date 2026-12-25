// N3096 6.3.2.3 and 6.5.4. The nested call supplies one pointer to the original element.
static void *locate(int *data, int *index) {
    return data + (*index)++;
}

int main(void) {
    int data[] = {7, 13, 21};
    int i = 1;
    int *p = (int *)locate(data, &i);
    if (i != 2 || p != data + 1) return 1;
    *p = 42;
    const void *view = data;
    return ((const int *)view)[1] != 42 || data[2] != 21;
}
