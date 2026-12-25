// N3096 6.2.4 and 6.7.10. Reassign a slot and observe it on the next call.
static int first = 3;
static int second = 7;

static int step(void) {
    static int *choices[] = {&first, &second};
    int value = *choices[0];
    choices[0] = choices[1];
    return value;
}

int main(void) {
    if (step() != 3) return 1;
    return step() != 7;
}
