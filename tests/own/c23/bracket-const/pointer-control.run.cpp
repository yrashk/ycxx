// [dcl.fct]. Top-level const on a pointer parameter leaves its signature unchanged.
void increment(int values[2]);

void increment(int *const values) {
    ++values[1];
}

int main() {
    int values[2] = {11, 14};
    increment(values);
    return values[0] != 11 || values[1] != 15;
}
