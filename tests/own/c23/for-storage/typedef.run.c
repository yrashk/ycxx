// N3096 6.8.5.3. The typedef is visible in the condition, step and body.
int main(void) {
    int Step = 13;
    int i = 0;
    int sum = 0;
    for (typedef int Step; i < (Step)4; i += (Step)1) {
        Step current = i;
        if (current == 2) continue;
        sum += current;
    }
    return Step != 13 || i != 4 || sum != 4;
}
