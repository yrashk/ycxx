// N3096 6.2.1p7. The declarator hides the typedef until the block ends.
typedef short Pair[2];

int main(void) {
    {
        Pair Pair = {-7, 8};
        if (Pair[0] + Pair[1] != 1) return 1;
    }
    Pair restored = {42};
    return restored[0] != 42 || restored[1] != 0;
}
