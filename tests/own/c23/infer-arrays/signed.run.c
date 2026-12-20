// N3096 6.2.7 and 6.7.10p23. The trailing comma adds no element.
extern int scores[];

static int read_at(int i) {
    return scores[i];
}

int scores[] = {-7, 0, +19,};
extern int scores[];
extern int scores[3];

int main(void) {
    if (sizeof scores != 3 * sizeof(int)) return 1;
    if (read_at(0) != -7 || read_at(1) || read_at(2) != 19) return 2;
    scores[2] = 42;
    return read_at(2) != 42;
}
