// N3096 6.7.3. The block declaration preserves the element qualifier.
const int weights[3] = {2, 4, 6};

int main(void) {
    extern const int weights[3];
    const int *p = weights;
    return p[0] + p[2] != 8;
}
