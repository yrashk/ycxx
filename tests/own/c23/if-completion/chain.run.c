// N3096 6.8.4.1. Each selected compound statement ends with a return.
static int classify(int x, int *calls) {
    if (x < 0) {
        *calls += 1;
        return 7;
    } else if (x == 0) {
        *calls += 2;
        return 11;
    } else {
        *calls += 4;
        return 13;
    }
}

int main(void) {
    int calls = 0;
    if (classify(0, &calls) != 11 || calls != 2) return 1;
    if (classify(-1, &calls) != 7 || calls != 3) return 2;
    return classify(1, &calls) != 13 || calls != 7;
}
