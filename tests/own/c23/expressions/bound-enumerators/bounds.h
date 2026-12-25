enum Limits { Last = 4, Width = 3 };
typedef int Cell;

void fill(int base, int *out) {
    int start, left[1 + Last], right[Last + 2];
    start = base;
    left[4] = start + 7;
    right[5] = left[4] + 2;
    if (sizeof left != 5 * sizeof(int) || sizeof right != 6 * sizeof(int)) {
        *out = -1;
    } else {
        *out = right[5];
    }
}

int main(void) {
    int result = 0;
    fill(8, &result);
    if (result != 17) return 1;
    {
        Cell Width[Width] = {5};
        if (sizeof Width != 3 * sizeof(Cell)) return 2;
        Width[2] = Width[0] + result;
        if (Width[2] != 22 || Width[1] != 0) return 3;
    }
    Cell tail[Width + 1];
    return sizeof tail != 4 * sizeof(Cell);
}
