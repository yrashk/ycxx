// N3096 6.5.15 and 6.6p3. An inner selection cannot re-enable a skipped arm.
static int outer = 0 ? (1 ? 1 / 0, 2 : 3) : 19;
static int inner = 1 ? 0 ? 4, 5, 6 : 23 : (7, 8);

int main(void) {
    return outer != 19 || inner != 23;
}
