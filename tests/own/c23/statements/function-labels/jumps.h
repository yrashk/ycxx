static int collect(int left, int limit) {
    int total = 0;
    int *saved = &total;
    if (left == 0) goto done;
again:
    total += left;
    {
        int remaining = limit - total;
        if (remaining < 0) goto done;
    }
    --left;
    if (left > 0) goto again;
    total += 100;
done:
    if (saved != &total) return -1;
    return *saved;
}

int main(void) {
    if (collect(0, 0) != 0) return 1;
    if (collect(4, 6) != 7) return 2;
    return collect(4, 10) != 110;
}
