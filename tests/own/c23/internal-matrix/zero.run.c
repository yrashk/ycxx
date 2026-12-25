// N3096 6.2.4 and 6.9.2. Both arrays have independent zero-initialized storage.
static unsigned int omitted[7][11];
static unsigned int empty[7][11] = {};

int main(void) {
    if (sizeof omitted != 77 * sizeof(unsigned int) || sizeof empty != sizeof omitted) return 1;
    if (omitted[0][0] || omitted[6][10] || empty[0][0] || empty[6][10]) return 2;
    omitted[0][0] = 3;
    empty[6][10] = 5;
    if (omitted[0][0] != 3 || empty[6][10] != 5) return 3;
    return omitted[6][10] || empty[0][0];
}
