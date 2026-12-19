// N3096 6.5.2.1-2, 6.5.2.4 and 6.5.16. The call and index update distinct objects.
static int *view(int *data, int *calls) {
    *calls += 1;
    return data;
}

int main(void) {
    int data[4] = {1, 2, 3, 4};
    int calls = 0;
    int index = 0;
    view(data, &calls)[index++] = 17;
    if (calls != 1 || index != 1 || data[0] != 17) return 1;
    view(data, &calls)[index++] += 40;
    if (calls != 2 || index != 2 || data[1] != 42) return 2;
    view(data, &calls)[index++]++;
    if (calls != 3 || index != 3 || data[2] != 4) return 3;
    view(data, &calls)[index++]--;
    if (calls != 4 || index != 4 || data[3] != 3) return 4;
    return 0;
}
