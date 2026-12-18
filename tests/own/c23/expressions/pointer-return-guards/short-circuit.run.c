// N3096 §§6.5.13–14. Both operands return pointers, with independent counts.
int left_calls;
int right_calls;

int *left(int *p) {
    left_calls++;
    return p;
}

int *right(int *p) {
    right_calls++;
    return p;
}

int main(void) {
    int zero = 0;
    int result = left(0) && right(&zero);
    if (result != 0 || left_calls != 1 || right_calls != 0) return 1;
    result = left(&zero) || right(0);
    if (result != 1 || left_calls != 2 || right_calls != 0) return 2;
    result = left(&zero) && right(&zero);
    if (result != 1 || left_calls != 3 || right_calls != 1) return 3;
    result = left(0) || right(0);
    if (result != 0 || left_calls != 4 || right_calls != 2) return 4;
    result = left(&zero) && right(0);
    if (result != 0 || left_calls != 5 || right_calls != 3) return 5;
    result = left(0) || right(&zero);
    if (result != 1 || left_calls != 6 || right_calls != 4) return 6;
    return 0;
}
