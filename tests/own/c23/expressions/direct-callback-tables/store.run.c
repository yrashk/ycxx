// N3096 6.5.16.1 and 6.5.2.2. Call through the replaced element.
// EXIT: 0
int first(int n) { return n + 23; }
int second(int n) { return n - 11; }

int main(void) {
    int (*local[2])(int) = {first, second};
    local[0] = second;
    return local[0](11);
}
