// N3220 6.7.4, 6.7.9p3 and 6.5.4.4.
typedef const unsigned short Frozen;
typedef Frozen Sample;

int main(void) {
    if (sizeof(Sample) != sizeof(unsigned short))
        return 1;
    if (sizeof(Frozen) != sizeof(Sample))
        return 2;
    return 0;
}
