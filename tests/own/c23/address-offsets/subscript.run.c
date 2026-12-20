// N3096 6.5.2.1, 6.5.3.2 and 6.6. Address formation does not load the element.
static const unsigned short values[] = {9, 11, 13};
const unsigned short *second = &values[1];
const unsigned short *reverse = 1 + values;
const unsigned short *limit = &values[3];

int main(void) {
    if (second != reverse || *second != 11) return 1;
    if (limit - values != 3 || limit - second != 2) return 2;
    return *(limit - 1) != 13;
}
