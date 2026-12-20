// N3096 6.5.2.2 and 6.8.3. A grouped call statement evaluates its argument once.
static void add(int *target, int amount) {
    *target += amount;
}

int main(void) {
    int total = 1;
    int step = 3;
    (add)(&total, step++);
    if (total != 4 || step != 4) return 1;
    ((add))(&total, step);
    return total != 8;
}
