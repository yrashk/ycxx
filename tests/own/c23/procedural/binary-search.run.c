// WG14 N3096 6.5.5, 6.5.2.1, 6.8.5.1. Search [low, high) for the first match.
static int first_index(const int values[], int count, int key) {
    int low = 0;
    int high = count;
    while (low < high) {
        int mid = low + (high - low) / 2;
        if (values[mid] < key)
            low = mid + 1;
        else
            high = mid;
    }
    if (low < count && values[low] == key)
        return low;
    return -1;
}

int main(void) {
    int values[] = {-9, -2, 0, 0, 0, 7, 12, 20};
    if (first_index(values, 0, -9) != -1)
        return 1;
    if (first_index(values, 8, -9) != 0 || first_index(values, 8, 20) != 7)
        return 2;
    if (first_index(values, 8, 0) != 2)
        return 3;
    if (first_index(values, 8, 6) != -1)
        return 4;
    if (first_index(values, 8, -10) != -1 || first_index(values, 8, 21) != -1)
        return 5;
    return 0;
}
