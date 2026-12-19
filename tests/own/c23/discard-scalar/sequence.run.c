// N3096 6.5.15, 6.5.17 and 6.8.3. Each choice sees the previous update.
static int record(int *log, int digit) {
    *log = *log * 10 + digit;
    return *log;
}

int main(void) {
    int trace = 0;
    42;
    3 + record(&trace, 1);
    trace ? record(&trace, 2) : record(&trace, 3);
    if (trace != 12) return 1;
    0, record(&trace, 4), !trace ? record(&trace, 5) : record(&trace, 6);
    return trace != 1246;
}
