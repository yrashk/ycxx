// N3096 6.2.1 and 6.6. The earlier parameter hides the one-byte typedef.
typedef char T;
int inspect(int T, int values[sizeof(T) == sizeof(int) ? 3 : 0]);

int inspect(int T, int values[sizeof T == sizeof(int) ? 3 : 0]) {
    return T + values[2];
}

int main(void) {
    int data[3] = {1, 2, 7};
    if (sizeof(T) != 1) return 1;
    return inspect(11, data) != 18;
}
