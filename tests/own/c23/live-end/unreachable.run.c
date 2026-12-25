// N3096 6.8.6.4. The trailing statement cannot execute after either return.
static int choose(int flag, int *out) {
    if (flag) return 7;
    return 11;
    ++*out;
}

int main(void) {
    int calls = 0;
    if (choose(0, &calls) != 11 || choose(1, &calls) != 7) return 1;
    return calls;
}
