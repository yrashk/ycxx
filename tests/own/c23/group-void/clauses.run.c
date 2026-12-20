// N3096 6.8.5.3. A continue still evaluates the grouped step expression.
static void advance(int *p) {
    ++*p;
}

int main(void) {
    int starts = 0;
    int steps = 0;
    int visits = 0;
    for (((advance(&starts))); visits < 3; (((void)++steps))) {
        ++visits;
        if (visits == 2) continue;
        if (steps != visits - 1) return 1;
    }
    if (starts != 1 || steps != 3) return 2;
    for (((void)++starts); visits < 5; ((advance(&steps)))) {
        ++visits;
    }
    return starts != 2 || steps != 5;
}
