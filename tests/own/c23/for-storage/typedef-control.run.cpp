// [stmt.for]. The typedef in the initializer is visible throughout the loop.
int main() {
    int i = 0;
    for (typedef int Step; i < (Step)3; i += (Step)1) {
        Step n = i;
        if (n == 2) break;
    }
    return i != 2;
}
