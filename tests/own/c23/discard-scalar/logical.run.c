// N3096 6.5.13-14 and 6.8.3. Skipping the right operand skips its effects.
static int tick(int *n) {
    return ++*n;
}

int main(void) {
    int count = 0;
    0 && tick(&count);
    1 || tick(&count);
    if (count != 0) return 1;
    !count && tick(&count);
    if (count != 1) return 2;
    !count || tick(&count);
    if (count != 2) return 3;
    !tick(&count);
    return count != 3;
}
