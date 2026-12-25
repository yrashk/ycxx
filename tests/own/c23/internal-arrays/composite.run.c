// N3096 6.2.7, 6.7.10 and 6.9.2. Earlier bounds also apply to the omitted elements.
static int row[4];
extern int row[];
static int row[] = {17};
static unsigned int bins[3];
static unsigned int bins[] = {};

int main(void) {
    if (sizeof row != 4 * sizeof(int) || sizeof bins != 3 * sizeof(unsigned int)) return 1;
    if (row[0] != 17 || row[1] || row[2] || row[3]) return 2;
    if (bins[0] || bins[1] || bins[2]) return 3;
    row[3] = -5;
    bins[2] = 13;
    return row[3] != -5 || bins[2] != 13;
}
