// WG14 N3096 6.5.13, 6.5.2.1, 6.8.5. Stop before reading past the left edge.
static void insertion_sort(int values[], int count) {
    for (int i = 1; i < count; ++i) {
        int key = values[i];
        int j = i;
        while (j > 0 && values[j - 1] > key) {
            values[j] = values[j - 1];
            --j;
        }
        values[j] = key;
    }
}

int main(void) {
    int values[] = {11, 4, 0, 4, -7, 3, -2, -11};
    int expected[] = {11, -7, -2, 0, 3, 4, 4, -11};
    insertion_sort(values + 1, 6);
    for (int i = 0; i < 8; ++i)
        if (values[i] != expected[i])
            return 1;
    insertion_sort(values + 1, 6);
    for (int i = 0; i < 8; ++i)
        if (values[i] != expected[i])
            return 2;
    return 0;
}
