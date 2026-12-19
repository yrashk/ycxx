// N3096 §§6.5, 6.5.8. Distinct counters permit either operand order.
int left_calls;
int right_calls;

int *left(int *p) {
    left_calls++;
    return p;
}

const int *right(const int *p) {
    right_calls++;
    return p;
}

int main(void) {
    int data[2];
    int result = left(data + 1) > right(data);
    if (result != 1 || left_calls != 1 || right_calls != 1) return 1;
    result = right(data + 1) <= left(data);
    if (result != 0 || left_calls != 2 || right_calls != 2) return 2;
    return 0;
}
